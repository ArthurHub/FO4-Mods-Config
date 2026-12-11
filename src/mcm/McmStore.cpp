#include "McmStore.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_set>
#include <variant>

#include "McmHotkeys.h"
#include "core/common/CommonUtils.h"
#include "core/perf/Perf.h"
#include "model/Colors.h"
#include "model/SessionEvents.h"
#include "model/SettingValues.h"

using namespace mods_config;

namespace
{
    // the least and the most a whole number of Papyrus is
    constexpr double MIN_WHOLE = -2147483648.0;
    constexpr double MAX_WHOLE = 2147483647.0;

    // the decimals a number of a text input has at most, as MCM's menu shows it
    constexpr double NUMBER_DECIMALS = 1e6;

    /**
     * A text in small letters: MCM knows a mod and a hotkey by their names in any letter case.
     */
    std::string lowerText(const std::string_view text)
    {
        std::string lower(text);
        std::ranges::transform(lower, lower.begin(), [](const unsigned char letter) {
            return static_cast<char>(std::tolower(letter));
        });
        return lower;
    }

    /**
     * A number as the text of a text input that takes one, as MCM's menu shows it: a whole number is cut at
     * its point, and a number has 6 decimals at most, written as short as it can be.
     */
    std::string numberText(const model::Setting& setting, const double number)
    {
        if (setting.valueType == model::StoredType::Int) {
            return std::format("{}", static_cast<int>(std::clamp(number, MIN_WHOLE, MAX_WHOLE)));
        }
        return std::format("{}", static_cast<float>(std::round(number * NUMBER_DECIMALS) / NUMBER_DECIMALS));
    }

    /**
     * The number a text is, all of it: none for a text with anything else in it, and for an empty one.
     */
    std::optional<double> textNumber(const std::string& text)
    {
        double number = 0.0;
        const auto* end = text.data() + text.size();
        const auto [read, error] = std::from_chars(text.data(), end, number);
        return error == std::errc() && read == end && std::isfinite(number) ? std::optional(number) : std::nullopt;
    }

    /**
     * The text a text input that takes a number is set to: the number that is typed, as MCM's menu shows it.
     * None for a text that is no number of the field's type: a whole number has no point.
     */
    std::optional<std::string> typedNumberText(const model::Setting& setting, const model::Value& value)
    {
        const auto* text = std::get_if<std::string>(&value);
        const auto number = text ? textNumber(*text) : std::nullopt;
        if (!number || (setting.valueType == model::StoredType::Int && text->find_first_not_of("-0123456789") != std::string::npos)) {
            return std::nullopt;
        }
        return numberText(setting, *number);
    }

    /**
     * The value a setting has with none: a switcher is off, a slider is at its least, and a stepper and a
     * dropdown are at their first option. A text input that takes a number is 0.
     */
    model::Value valueWithNone(const model::Setting& setting)
    {
        switch (setting.type) {
        case model::SettingType::Switcher:
            return false;
        case model::SettingType::Slider:
            return setting.valueOptions.min;
        case model::SettingType::Stepper:
        case model::SettingType::Dropdown:
            return setting.valueOptions.options.empty() ? model::Value(0) : setting.valueOptions.options.front().value;
        case model::SettingType::TextInput:
            break;
        case model::SettingType::Color:
            return std::string("0,0,0");
        default:
            break;
        }
        return model::isNumberField(setting) ? std::string("0") : std::string();
    }

    /**
     * Whether the value of a setting is a text as its storage has it: the one of a text input that takes a
     * text, and of a choice whose options are texts, as the files of a `dropdownFiles` are for a storage that
     * keeps a text. A text input that takes a number has the text of the number its storage keeps.
     */
    bool keepsText(const model::Setting& setting)
    {
        const auto& options = setting.valueOptions.options;
        return (setting.type == model::SettingType::TextInput && !model::isNumberField(setting)) ||
               (!options.empty() && std::holds_alternative<std::string>(options.front().value));
    }

    /**
     * The number of a global as the value of a setting, as MCM's menu reads it: a switcher is on at 1 and
     * off at any other number, and a stepper and a dropdown have the option whose place is the number.
     * A text input that takes a number has its text. None for a setting that keeps no number.
     */
    std::optional<model::Value> fromNumber(const model::Setting& setting, const float number)
    {
        switch (setting.type) {
        case model::SettingType::Switcher:
            return common::fEqual(number, 1.0f);
        case model::SettingType::Slider:
            return number;
        case model::SettingType::Stepper:
        case model::SettingType::Dropdown:
            return static_cast<int>(std::lround(number));
        case model::SettingType::TextInput:
            if (model::isNumberField(setting)) {
                return numberText(setting, number);
            }
            break;
        }
        return std::nullopt;
    }

    /**
     * A value as the number a global keeps it as: 1 and 0 for a switcher. None for a text.
     */
    std::optional<float> toNumber(const model::Value& value)
    {
        if (const auto* on = std::get_if<bool>(&value)) {
            return *on ? 1.0f : 0.0f;
        }
        if (const auto* whole = std::get_if<int>(&value)) {
            return static_cast<float>(*whole);
        }
        if (const auto* number = std::get_if<float>(&value)) {
            return *number;
        }
        return std::nullopt;
    }

    /**
     * The text of a ModSetting as the number MCM reads it as: a bool is off at `0` and on at any other
     * text, and a whole number and a number are read up to what is no part of one. None for a text that
     * starts with no number, and for one MCM keeps as a text.
     */
    std::optional<float> modSettingNumber(const model::ModSettingStorage::Type type, const std::string& text)
    {
        using Type = model::ModSettingStorage::Type;
        const auto* end = text.data() + text.size();
        switch (type) {
        case Type::Bool:
            return text != "0" ? 1.0f : 0.0f;
        case Type::Int: {
            int whole = 0;
            return std::from_chars(text.data(), end, whole).ec == std::errc() ? std::optional(static_cast<float>(whole)) : std::nullopt;
        }
        case Type::Float: {
            float number = 0.0f;
            return std::from_chars(text.data(), end, number).ec == std::errc() ? std::optional(number) : std::nullopt;
        }
        case Type::String:
            break;
        }
        return std::nullopt;
    }

    /**
     * The text of a ModSetting that is in neither of MCM's files, as what MCM reads for it: off, -1 for a
     * number, and an empty text. A setting of a choice then shows no option.
     */
    std::string unknownModSettingText(const model::StoredType type)
    {
        switch (type) {
        case model::StoredType::Bool:
            return "0";
        case model::StoredType::Int:
        case model::StoredType::Float:
            return "-1";
        case model::StoredType::String:
            break;
        }
        return {};
    }

    /**
     * The value of a setting that is a ModSetting, from the text MCM's files have for it. A setting whose
     * value is a text has the text as it is written. One whose text is no number for a setting that keeps one
     * is not available, with the reason.
     */
    model::StoredValue modSettingValue(const model::Setting& setting, const model::ModSettingStorage& modSetting, const std::string& text)
    {
        if (keepsText(setting)) {
            return { .value = text, .available = true, .reason = {} };
        }
        if (const auto number = modSettingNumber(modSetting.type, text)) {
            if (auto value = fromNumber(setting, *number)) {
                return { .value = std::move(*value), .available = true, .reason = {} };
            }
        }
        return { .value = valueWithNone(setting),
            .available = false,
            .reason = std::format("Not available: the ModSetting {} is '{}' in MCM's files, which is no number.", modSetting.name, text) };
    }

    /**
     * A value as the type its storage keeps it in, which MCM's function and a script's property take, as Papyrus
     * casts it (`model::asStoredType`). A text is first read as a number, as a text input that takes one gives it.
     * None for a number as a text, and a text that is no number as a number.
     */
    std::optional<model::Value> typedValue(const model::StoredType type, const model::Value& value)
    {
        if (const auto* text = std::get_if<std::string>(&value); text && type != model::StoredType::String) {
            const auto number = textNumber(*text);
            return number ? model::asStoredType(static_cast<float>(*number), type) : std::nullopt;
        }
        return model::asStoredType(value, type);
    }

    /**
     * The value of a setting that is a property of a script, from the value the script has for it. A bool is
     * on at any number but 0, as MCM's menu reads it, and a setting whose value is a text has a number as its
     * text. One that is not in the game is not available, and neither is a text for a setting that keeps a
     * number, with the reason.
     */
    model::StoredValue propertyValue(const model::Setting& setting, const model::PropertyStorage& property, const std::optional<model::Value>& stored)
    {
        if (!stored) {
            return { .value = valueWithNone(setting),
                .available = false,
                .reason = std::format("Not available: the property {} of the form {:X} of {} is not in the game.", property.name, property.formId, property.plugin) };
        }
        const auto number = toNumber(*stored);
        if (keepsText(setting)) {
            const auto* text = std::get_if<std::string>(&*stored);
            return { .value = text ? *text : std::format("{}", *number), .available = true, .reason = {} };
        }
        if (number) {
            const auto isBool = property.type == model::StoredType::Bool;
            if (auto value = fromNumber(setting, isBool && common::fNotEqual(*number, 0.0f) ? 1.0f : *number)) {
                return { .value = std::move(*value), .available = true, .reason = {} };
            }
        }
        return { .value = valueWithNone(setting),
            .available = false,
            .reason = std::format("Not available: the property {} of the form {:X} of {} is a text, which is no number.", property.name, property.formId, property.plugin) };
    }

    /**
     * A value as the text MCM's menu puts in a parameter: a switcher is `1` and `0`, a choice is the place
     * of its option, and a number is written as short as it can be.
     */
    std::string valueText(const model::Value& value)
    {
        if (const auto* on = std::get_if<bool>(&value)) {
            return *on ? "1" : "0";
        }
        if (const auto* whole = std::get_if<int>(&value)) {
            return std::format("{}", *whole);
        }
        if (const auto* number = std::get_if<float>(&value)) {
            return std::format("{}", *number);
        }
        return std::get<std::string>(value);
    }

    constexpr std::string_view VALUE_TOKEN = "{value}";

    /**
     * An argument of a call with the value its row is set to: the value is put in the argument's text, in
     * place of its first `{value}`, and the text is given in the argument's type, as MCM's menu does.
     * A text that is no number is 0, a whole number is cut at its point, and a bool is on at any number but 0.
     */
    model::Value filledArgument(const model::ValueArgument& argument, const model::Value& value)
    {
        auto text = argument.text;
        if (const auto token = text.find(VALUE_TOKEN); token != std::string::npos) {
            text.replace(token, VALUE_TOKEN.size(), valueText(value));
        }
        if (argument.type == model::StoredType::String) {
            return text;
        }
        double number = 0.0;
        const auto* end = text.data() + text.size();
        if (const auto [read, error] = std::from_chars(text.data(), end, number); error != std::errc() || read != end) {
            number = 0.0;
        }
        switch (argument.type) {
        case model::StoredType::Bool:
            return common::fNotEqual(static_cast<float>(number), 0.0f);
        case model::StoredType::Int:
            return static_cast<int>(std::clamp(number, MIN_WHOLE, MAX_WHOLE));
        default:
            return static_cast<float>(number);
        }
    }

    /**
     * Adds the settings of the items to the map, each by its id, with those of the groups among them.
     */
    void addSettings(const std::vector<model::Item>& items, std::map<std::string, const model::Setting*, std::less<>>& settings)
    {
        for (const auto& item : items) {
            if (const auto* setting = std::get_if<model::Setting>(&item)) {
                settings.try_emplace(setting->id, setting);
            } else if (const auto* group = std::get_if<model::Group>(&item)) {
                addSettings(group->items, settings);
            }
        }
    }

    /**
     * Adds the mods the hotkey rows of the items name, with those of the groups among them, each by its name in small
     * letters to the name a row has it by.
     */
    void addHotkeyMods(const std::vector<model::Item>& items, std::map<std::string, std::string, std::less<>>& mods)
    {
        for (const auto& item : items) {
            if (const auto* hotkey = std::get_if<model::Hotkey>(&item); hotkey && !hotkey->modName.empty()) {
                mods.try_emplace(lowerText(hotkey->modName), hotkey->modName);
            } else if (const auto* group = std::get_if<model::Group>(&item)) {
                addHotkeyMods(group->items, mods);
            }
        }
    }

    /**
     * Where a setting keeps its value, as the log names it for a change that is not written.
     */
    std::string storageName(const model::Setting& setting)
    {
        if (const auto* global = std::get_if<model::GlobalStorage>(&setting.storage)) {
            return std::format("the global {:X} of {}", global->formId, global->plugin);
        }
        if (const auto* property = std::get_if<model::PropertyStorage>(&setting.storage)) {
            return std::format("the property {} of the form {:X} of {}", property->name, property->formId, property->plugin);
        }
        if (const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage)) {
            return std::format("the ModSetting {}", modSetting->name);
        }
        return std::format("'{}'", setting.text);
    }
}

namespace mods_config::mcm
{
    McmStore::McmStore(std::filesystem::path mcmFolder)
        : _mcmFolder(std::move(mcmFolder))
    {}

    /**
     * Tells the scripts that the menu is opened, as MCM's menu does with `OnMCMOpen`.
     */
    void McmStore::menuOpened()
    {
        _minimized = false;
        _changesApplied = false;
        sendEvent("OnMCMOpen");
    }

    /**
     * Tells the scripts that the menu is closed, as MCM's menu does with `OnMCMClose`. The menu ends the
     * session of its mod before it. Nothing where they were told so as the menu minimized.
     */
    void McmStore::menuClosed()
    {
        if (!std::exchange(_minimized, false)) {
            sendEvent("OnMCMClose");
        }
    }

    /**
     * Tells the scripts that the menu is closed as it minimizes, as the player leaves it to see the game: a script that
     * applies its values as MCM's menu closes applies the session's changes, which a Revert sets back.
     */
    void McmStore::menuMinimized()
    {
        if (std::exchange(_minimized, true)) {
            return;
        }
        _changesApplied = _changesApplied || !_changes.empty();
        sendEvent("OnMCMClose");
    }

    /**
     * Tells the scripts that the menu is opened again as it is shown, after it minimized.
     */
    void McmStore::menuRestored()
    {
        if (std::exchange(_minimized, false)) {
            sendEvent("OnMCMOpen");
        }
    }

    /**
     * Tells the scripts that the menu closed and opened again after a Revert, where a minimize had them apply the
     * changes it set back, so they apply the values set back.
     */
    void McmStore::reapplyReverted()
    {
        if (!_changesApplied) {
            return;
        }
        _changesApplied = !_changes.empty();
        sendReopened();
    }

    /**
     * Tells the scripts that the menu closed and opened again, so they apply its values. While it is minimized they
     * were told that it closed, and its Restore tells them that it opened: they are told that it closed alone, so the
     * last they hear is still that it is closed.
     */
    void McmStore::sendReopened()
    {
        sendEvent("OnMCMClose");
        if (!_minimized) {
            sendEvent("OnMCMOpen");
        }
    }

    /**
     * Starts the session of a mod, after it ends the one of the mod before it: the settings of an id are the
     * mod's. Its ModSettings are read from MCM's files now, and the player's file again as another of its pages
     * is shown: MCM writes it on every set, so the files have what MCM has. Its hotkeys are read now alone: MCM
     * writes their file as its own menu closes, with those of each mod a hotkey row names. The options a choice reads
     * in the game are read now, and again as another page is shown.
     * The scripts are told that the mod is shown, as MCM's menu tells them for a press on the mod's row.
     */
    void McmStore::open(const model::Mod& mod)
    {
        close();
        _modName = mod.name;
        _hotkeysEntry = mod.name == HOTKEYS_ENTRY_NAME;
        _boundOnly = _hotkeysEntry && _readBoundOnly && _readBoundOnly();
        _modSettings.load(_mcmFolder, mod.name);
        std::map<std::string, std::string, std::less<>> hotkeyMods{ { lowerText(mod.name), mod.name } };
        addHotkeyMods(mod.frontPage.items, hotkeyMods);
        addSettings(mod.frontPage.items, _settings);
        for (const auto& page : mod.pages) {
            addHotkeyMods(page.items, hotkeyMods);
            addSettings(page.items, _settings);
        }
        std::size_t hotkeys = 0;
        for (const auto& [lower, name] : hotkeyMods) {
            auto& keybinds = _keybinds[lower];
            keybinds.load(_mcmFolder, name);
            hotkeys += keybinds.size();
        }
        _keyNotes.reset();
        _options.read(mod);
        logger::debug("Read {} ModSettings and {} hotkeys of '{}' from MCM's files", _modSettings.size(), hotkeys, mod.name);
        for (const auto& [id, setting] : _settings) {
            if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting->storage)) {
                for (const auto* part : colorParts(*color)) {
                    if (part) {
                        _colorOfPart.insert_or_assign(part, setting);
                    }
                }
            }
        }
        sendEvent("OnMCMMenuOpen");
        sendEvent("OnMCMMenuOpen|" + _modName);
    }

    /**
     * Ends the session of the mod: its values are forgotten, and the scripts are told that it is left, which they are
     * not with no mod. A change the player made stays, as the panel asks to Save or Discard before it leaves a mod with
     * one: one that is still there is kept, as by a Save, so a DLL that reads MCM's file is told of a ModSetting it
     * wrote.
     * It does not read the mod, which can be gone by now: the menu's mods are replaced before it is called.
     */
    void McmStore::close()
    {
        if (!_changes.empty()) {
            logger::info("The session of '{}' ends with {} changes, which are kept", _modName, _changes.size());
        }
        waitForPauseMenu();
        if (!_modName.empty()) {
            sendEvent("OnMCMMenuClose|" + _modName);
        }
        _modName.clear();
        _hotkeysEntry = false;
        _modSettings.load({}, {});
        _keybinds.clear();
        _options.clear();
        _held.clear();
        _propertyWrites.clear();
        _settings.clear();
        _colorOfPart.clear();
        _changes.clear();
        _changesApplied = false;
        if (!_pickedKeys.empty()) {
            logger::info("The session of '{}' ends with {} keys picked for hotkeys, which are dropped", _modName, _pickedKeys.size());
        }
        _pickedKeys.clear();
        _lastSave.reset();
        _saveFailure.clear();
    }

    /**
     * Reads the player's file of the ModSettings of the mod that is selected again, as another of its pages is
     * shown, so a value a script set since shows there: MCM writes the file on every set, also one of a script.
     * The options a choice reads in the game are read again too, as a script can change its list.
     * Nothing with no mod selected.
     */
    void McmStore::pageShown()
    {
        if (_modName.empty()) {
            return;
        }
        _options.readAgain();
        if (const auto changed = _modSettings.readAgain()) {
            logger::debug("Read the ModSettings of '{}' from MCM's files again: {} changed", _modName, changed);
        }
    }

    /**
     * The value of a setting, as its storage has it now: a change is written as it is made.
     */
    model::StoredValue McmStore::value(const model::Setting& setting)
    {
        if (auto entryValue = _hotkeysEntry ? hotkeysEntryValue(setting.id) : std::nullopt) {
            return std::move(*entryValue);
        }
        return stored(setting);
    }

    /**
     * The value a setting's storage has, read now: another mod or the console can change a global at any
     * time. A ModSetting is the one of the mod that is selected, as its files had it when they were last read,
     * or as a Save wrote it since.
     * A property of a script is read from the script now too.
     * A ModSetting that is in neither of MCM's files is what MCM reads for it, until it is set and held.
     * A global that is not in the game is not available, with the reason, and neither is a property that is
     * not in the game, a value of a storage the store does not read, and a choice whose list of options is not
     * in the game. A color kept in sliders of its own is their `r,g,b` or `r,g,b,a`, and is not available while one of them is not.
     */
    model::StoredValue McmStore::stored(const model::Setting& setting)
    {
        if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting.storage)) {
            return model::colorPartsValue(colorParts(*color), [this](const model::Setting& part) {
                return stored(part);
            });
        }
        if (const auto reason = _options.notAvailable(setting); !reason.empty()) {
            return { .value = valueWithNone(setting), .available = false, .reason = std::string(reason) };
        }
        if (std::holds_alternative<model::NoStorage>(setting.storage)) {
            const auto held = _held.find(&setting);
            return { .value = held != _held.end() ? held->second : valueWithNone(setting), .available = true, .reason = {} };
        }
        if (const auto* global = std::get_if<model::GlobalStorage>(&setting.storage)) {
            const auto number = getGlobal(*global);
            if (!number) {
                return { .value = valueWithNone(setting),
                    .available = false,
                    .reason = std::format("Not available: the global {:X} of {} is not in the game.", global->formId, global->plugin) };
            }
            if (auto value = fromNumber(setting, *number)) {
                return { .value = std::move(*value), .available = true, .reason = {} };
            }
        }
        if (const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage)) {
            if (const auto* text = _modSettings.find(modSetting->name)) {
                return modSettingValue(setting, *modSetting, *text);
            }
            if (const auto held = _held.find(&setting); held != _held.end()) {
                return { .value = held->second, .available = true, .reason = {} };
            }
            const auto unknown = unknownModSettingText(modSetting->type);
            return modSettingValue(setting, *modSetting, unknown);
        }
        if (const auto* property = std::get_if<model::PropertyStorage>(&setting.storage)) {
            const auto written = _propertyWrites.find(&setting);
            return propertyValue(setting, *property, written != _propertyWrites.end() ? std::optional(written->second.value) : getProperty(*property));
        }
        return { .value = valueWithNone(setting), .available = false, .reason = {} };
    }

    /**
     * The value of the setting of an id, which a condition names its setting by.
     */
    model::StoredValue McmStore::valueById(const std::string_view id)
    {
        if (auto entryValue = _hotkeysEntry ? hotkeysEntryValue(id) : std::nullopt) {
            return std::move(*entryValue);
        }
        const auto found = _settings.find(id);
        return found != _settings.end() ? value(*found->second) : model::StoredValue{};
    }

    /**
     * What the MCM Hotkeys entry's conditions read: its switch of the hotkeys that have a key alone, never dirty as it
     * is written at once, and whether a hotkey has a key, by `hotkeyBoundId`, the key MCM's files had as the entry was
     * selected or saved, so a key picked and not saved yet hides no row. None for any other id.
     */
    std::optional<model::StoredValue> McmStore::hotkeysEntryValue(const std::string_view id) const
    {
        if (id == HOTKEYS_BOUND_ONLY_ID) {
            return model::StoredValue{ .value = _boundOnly, .available = true };
        }
        const auto hotkey = hotkeyOfBoundId(id);
        if (!hotkey) {
            return std::nullopt;
        }
        const auto found = _keybinds.find(lowerText(hotkey->first));
        const auto key = found != _keybinds.end() ? found->second.key(hotkey->second) : std::nullopt;
        return model::StoredValue{ .value = key && key->keyCode != 0, .available = true };
    }

    /**
     * Sets a setting, as MCM's menu does: its value is written where its storage says, as it reads it back, then
     * the action of its row runs and the scripts are told it changed. A slider of a whole number has the nearest one.
     * A value that is the one its storage has changes nothing. The setting is dirty while its value is not the one
     * it had before the player first changed it, which Discard writes back.
     * A setting with no storage is held, with the action of its row and MCM's event, and is never dirty, as nothing
     * writes it, and so is a ModSetting that is in neither of MCM's files, which MCM does not set: as Sim Settlements
     * 2's switchers that show a group.
     * A text input that takes a number is set to the text of the number that is typed, as MCM's menu shows it.
     * A value that is set ends the last Save.
     * Returns false for a value that is not set: one of a storage that is not available or that the store does
     * not write, one its storage does not keep, and a text that is no number, for a text input that takes one.
     * A color kept in sliders of its own sets each of them, in their order, as its slider in MCM's menu would: each is
     * a change of its own, with its action and its event, and one whose value stays changes nothing.
     */
    bool McmStore::set(const model::Setting& setting, const model::Value& typed)
    {
        if (_hotkeysEntry && setting.id == HOTKEYS_BOUND_ONLY_ID) {
            const auto* on = std::get_if<bool>(&typed);
            if (!on) {
                return false;
            }
            _boundOnly = *on;
            if (_writeBoundOnly) {
                _writeBoundOnly(*on);
            }
            return true;
        }
        if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting.storage)) {
            const auto* text = std::get_if<std::string>(&typed);
            const auto parts = colorParts(*color);
            if (!text || std::ranges::contains(parts, nullptr)) {
                return false;
            }
            std::vector<model::Value> current;
            for (const auto* part : parts) {
                current.push_back(stored(*part).value);
            }
            const auto values = model::partsOfColor(parts, *text, current);
            if (values.empty()) {
                return false;
            }
            bool setAll = true;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (values[i]) {
                    setAll = set(*parts[i], *values[i]) && setAll;
                }
            }
            return setAll;
        }
        auto value = typed;
        if (model::isNumberField(setting)) {
            auto text = typedNumberText(setting, typed);
            if (!text) {
                logger::debug("A text that is no number is not set to '{}'", setting.text);
                return false;
            }
            value = std::move(*text);
        }
        const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage);
        if (std::holds_alternative<model::NoStorage>(setting.storage) || (modSetting && !_modSettings.find(modSetting->name))) {
            write(setting, value);
            written(setting, value);
            return true;
        }
        auto current = stored(setting);
        auto read = current.available ? readBack(setting, value) : std::nullopt;
        if (!read) {
            return false;
        }
        if (model::sameValue(*read, current.value)) {
            return true;
        }
        if (!change(setting, *read)) {
            return false;
        }
        _lastSave.reset();
        _saveFailure.clear();
        const auto before = std::ranges::find(_changes, &setting, &Change::setting);
        auto baseline = before != _changes.end() ? std::move(before->baseline) : std::move(current.value);
        if (before != _changes.end()) {
            _changes.erase(before);
        }
        if (!model::sameValue(*read, baseline)) {
            _changes.push_back({ .setting = &setting, .baseline = std::move(baseline) });
        }
        return true;
    }

    /**
     * Whether the player changed a setting from the value it had before, which a Save keeps: a color kept in sliders
     * of its own while one of them is changed.
     */
    bool McmStore::isDirty(const model::Setting& setting) const
    {
        if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting.storage)) {
            return std::ranges::any_of(colorParts(*color), [this](const model::Setting* part) {
                return part && isDirty(*part);
            });
        }
        return std::ranges::contains(_changes, &setting, &Change::setting);
    }

    /**
     * How many settings the player changed, and hotkeys a key was picked for: the parts of a color kept in sliders of its
     * own count once, as its one row.
     */
    std::size_t McmStore::dirtyCount() const
    {
        std::unordered_set<const model::Setting*> changed;
        for (const auto& change : _changes) {
            const auto color = _colorOfPart.find(change.setting);
            changed.insert(color != _colorOfPart.end() ? color->second : change.setting);
        }
        return changed.size() + _pickedKeys.size();
    }

    /**
     * The parts of a color kept in sliders of its own, of the mod that is selected, in their order. None for an id
     * that no setting of it has.
     */
    std::vector<const model::Setting*> McmStore::colorParts(const model::ColorPartsStorage& storage) const
    {
        std::vector<const model::Setting*> parts;
        for (const auto& id : storage.parts) {
            const auto found = _settings.find(id);
            parts.push_back(found != _settings.end() ? found->second : nullptr);
        }
        return parts;
    }

    /**
     * Keeps the changes, which are written already: their values are the settings' baselines now. The scripts are
     * told that the menu closed and opened again, as a script applies what its properties hold as MCM's menu closes.
     * Then, where the session wrote a ModSetting since its last Save, a DLL that reads its MCM file as the pause menu
     * closes is told that it did, as it is when MCM's menu, which is in the pause menu, is left: once MCM wrote the
     * file, which it does on Papyrus's time, see frameUpdate. The DLL is told at a Save alone, as the events go to
     * every listener of the game's menus.
     */
    std::expected<void, std::string> McmStore::save()
    {
        logger::info("Saved {} changes of '{}'", _changes.size(), _modName);
        _changes.clear();
        _changesApplied = false;
        _saveFailure.clear();
        if (!_pickedKeys.empty()) {
            std::erase_if(_pickedKeys, [this](PickedKey& picked) {
                picked.refused = !bindPicked(picked);
                return !picked.refused;
            });
            commitKeybinds();
            for (auto& keybinds : _keybinds | std::views::values) {
                keybinds.loadAgain(_mcmFolder);
            }
            _keyNotes.reset();
            if (!_pickedKeys.empty()) {
                const bool one = _pickedKeys.size() == 1;
                _saveFailure = std::format("MCM did not bind {} hotkey{}", _pickedKeys.size(), one ? "" : "s");
                logger::warn("MCM did not bind {} keys picked for hotkeys of '{}': its log says why", _pickedKeys.size(), _modName);
            }
        }
        sendReopened();
        waitForPauseMenu();
        _lastSave = 0;
        model::publishSaved(_modName, {});
        if (!_saveFailure.empty()) {
            return std::unexpected(_saveFailure);
        }
        return {};
    }

    /**
     * Binds a key picked for a hotkey, with MCM's own calls in the order its menu makes them: the key is taken from
     * whatever holds it first, then no key clears the hotkey's, and a key moves the hotkey's own, or binds one to a hotkey
     * with none, which MCM looks up in the mod's keybinds.json. Returns false where MCM refused it.
     */
    bool McmStore::bindPicked(const PickedKey& picked) const
    {
        const auto& mod = picked.mcmModName;
        if (picked.key.keyCode == 0) {
            const bool cleared = clearKeybind(mod, picked.mcmId);
            logger::info("Cleared the key of the hotkey '{}' of '{}': {}", picked.mcmId, mod, cleared ? "done" : "it had none");
            return true;
        }
        clearKeybind(picked.key);
        const auto name = keyName(picked.key.keyCode, picked.key.modifiers);
        if (remapKeybind(mod, picked.mcmId, picked.key) || setKeybind(mod, picked.mcmId, picked.key)) {
            logger::info("Bound {} to the hotkey '{}' of '{}'", name, picked.mcmId, mod);
            return true;
        }
        logger::warn("MCM did not bind {} to the hotkey '{}' of '{}'", name, picked.mcmId, mod);
        return false;
    }

    /**
     * Has the pause menu's events wait for MCM's file to have each ModSetting the session wrote since its last Save.
     * Nothing for a session that wrote none.
     */
    void McmStore::waitForPauseMenu()
    {
        if (_modSettingsWritten.empty()) {
            return;
        }
        if (!_pauseMenuWait) {
            _pauseMenuWait.emplace();
        }
        _pauseMenuWait->framesLeft = PAUSE_MENU_WAIT_FRAMES;
        auto& file = _pauseMenuWait->files[_modSettings.playerFile()];
        for (auto& [name, text] : _modSettingsWritten) {
            file.insert_or_assign(name, std::move(text));
        }
        _modSettingsWritten.clear();
    }

    /**
     * Tells the game's listeners of its menus that the pause menu opened and closed, after a Save wrote a ModSetting,
     * once MCM's player file has every ModSetting the Saves wrote: MCM writes it as it runs the call that sets one,
     * which is queued to Papyrus, and a DLL reads its MCM file as the pause menu closes. After
     * `PAUSE_MENU_WAIT_FRAMES` frames they are sent anyway, as for a value MCM had already and does not write again.
     * The menu calls it every frame, also while it is closed.
     */
    void McmStore::frameUpdate()
    {
        F4CF_PERF_FUNCTION();
        if (!_pauseMenuWait) {
            return;
        }
        const bool inFile = std::ranges::all_of(_pauseMenuWait->files, [](const auto& file) {
            return McmModSettings::fileHas(file.first, file.second);
        });
        if (!inFile && --_pauseMenuWait->framesLeft > 0) {
            return;
        }
        if (!inFile) {
            logger::warn("MCM's file does not have the ModSettings a Save wrote after {} frames: the pause menu's events are sent anyway", PAUSE_MENU_WAIT_FRAMES);
        }
        _pauseMenuWait.reset();
        sendPauseMenuEvents();
    }

    /**
     * Sets the settings the player changed back to the values they had before, in the reverse of the order each was
     * last changed, as a change is made: each is written, the action of its row runs and the scripts are told. So a
     * preset that is set back runs its script with the preset it had, which sets its rows back. What a script did
     * that the value set back does not undo stays. The last Save is over.
     */
    void McmStore::discard()
    {
        auto changes = std::move(_changes);
        _changes.clear();
        for (const auto& [setting, baseline] : changes | std::views::reverse) {
            change(*setting, baseline);
        }
        reapplyReverted();
        _pickedKeys.clear();
        _saveFailure.clear();
        _lastSave.reset();
        model::publishDiscarded(_modName);
    }

    /**
     * Sets one setting the player changed back to the value it had before, as discard does. It ends the last Save, as
     * a set does. A color kept in sliders of its own sets back each of them the player changed, and the scripts are
     * told once for them.
     */
    void McmStore::discard(const model::Setting& setting)
    {
        if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting.storage)) {
            const bool applied = std::exchange(_changesApplied, false);
            for (const auto* part : colorParts(*color)) {
                if (part) {
                    discard(*part);
                }
            }
            _changesApplied = applied;
            reapplyReverted();
            return;
        }
        const auto found = std::ranges::find(_changes, &setting, &Change::setting);
        if (found == _changes.end()) {
            return;
        }
        const auto baseline = std::move(found->baseline);
        _changes.erase(found);
        change(setting, baseline);
        reapplyReverted();
        _lastSave.reset();
        _saveFailure.clear();
        model::publishDiscarded(_modName, &setting);
    }

    /**
     * The value a dirty setting had before the player changed it, which its Discard writes back. None for a clean one.
     * A color kept in sliders of its own has the values its parts had, of those the player changed, and the others' now.
     */
    std::optional<model::Value> McmStore::savedValue(const model::Setting& setting)
    {
        if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting.storage)) {
            if (!isDirty(setting)) {
                return std::nullopt;
            }
            auto saved = model::colorPartsValue(colorParts(*color), [this](const model::Setting& part) {
                if (auto baseline = savedValue(part)) {
                    return model::StoredValue{ .value = std::move(*baseline), .available = true, .invalid = false, .reason = {} };
                }
                return stored(part);
            });
            return saved.available ? std::optional(std::move(saved.value)) : std::nullopt;
        }
        const auto found = std::ranges::find(_changes, &setting, &Change::setting);
        return found != _changes.end() ? std::optional(found->baseline) : std::nullopt;
    }

    /**
     * A frame of the panel starts: a property that was set is read from its script again once the script has the value,
     * or after `PROPERTY_WAIT_FRAMES`, as for a setter that keeps another. Then a setting whose storage has the value it
     * had before the player changed it, as a script set it back, is no change any more.
     */
    void McmStore::startFrame()
    {
        std::erase_if(_propertyWrites, [](auto& entry) {
            auto& [setting, written] = entry;
            const auto& property = std::get<model::PropertyStorage>(setting->storage);
            const auto read = getProperty(property);
            const bool arrived = read && model::sameValue(propertyValue(*setting, property, read).value, propertyValue(*setting, property, written.value).value);
            return arrived || --written.framesLeft <= 0;
        });
        std::erase_if(_changes, [this](const Change& change) {
            const auto current = stored(*change.setting);
            return current.available && model::sameValue(current.value, change.baseline);
        });
    }

    /**
     * The default of a setting: for a ModSetting, the value the mod's own `settings.ini` has for it, read as
     * the value of the player's file is. MCM has no default for a global and a property of a script.
     * None for a ModSetting the mod's file does not have, and for one whose text there is no value of the setting.
     * A color kept in sliders of its own has the defaults of its parts, and none while one of them has none.
     */
    std::optional<model::Value> McmStore::defaultValue(const model::Setting& setting)
    {
        if (const auto* color = std::get_if<model::ColorPartsStorage>(&setting.storage)) {
            auto defaults = model::colorPartsValue(colorParts(*color), [this](const model::Setting& part) {
                auto value = defaultValue(part);
                return model::StoredValue{ .value = value.value_or(model::Value()), .available = value.has_value(), .invalid = false, .reason = {} };
            });
            return defaults.available ? std::optional(std::move(defaults.value)) : std::nullopt;
        }
        const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage);
        const auto* text = modSetting ? _modSettings.findDefault(modSetting->name) : nullptr;
        if (!text) {
            return std::nullopt;
        }
        auto stored = modSettingValue(setting, *modSetting, *text);
        return stored.available ? std::optional(std::move(stored.value)) : std::nullopt;
    }

    /**
     * The key a hotkey of the mod that is selected is bound to, as MCM's files had it when the mod was
     * selected: MCM writes the player's file as its own menu closes, where a key is bound.
     * A hotkey the mod's `keybinds.json` does not have is not available, with the reason: MCM binds no key to it.
     */
    model::StoredValue McmStore::hotkey(const model::Hotkey& hotkey)
    {
        const auto* keybinds = keybindsOf(hotkey);
        const auto* name = keybinds ? keybinds->find(hotkey.id) : nullptr;
        if (!name) {
            return { .value = keyName(0, 0),
                .available = false,
                .reason =
                    hotkey.id.empty() ? "Not available: the hotkey has no id."s : std::format("Not available: the hotkey {} is not in the keybinds.json of the mod.", hotkey.id) };
        }
        const auto picked = pickedKey(modOf(hotkey), hotkey.id);
        if (picked == _pickedKeys.end()) {
            return { .value = *name, .available = true, .reason = sharedKey(hotkey) };
        }
        auto reason = picked->refused ? std::string("MCM did not bind it at the Save: MCM's log says why.") : heldBy(*picked);
        return { .value = keyName(picked->key.keyCode, picked->key.modifiers), .available = true, .reason = std::move(reason) };
    }

    /**
     * What a hotkey of the mod warns while a config spec's key binding has its bound key too, as both run on it: `Used by
     * My Mod: Open too.`.
     */
    std::string McmStore::sharedKey(const model::Hotkey& hotkey)
    {
        const auto* notes = keyNotes(hotkey);
        return notes ? notes->shared : std::string();
    }

    /**
     * What a hotkey of the mod's help line notes while its bound key is a control of the game too, as both run on it:
     * `Also the game's Activate.`.
     */
    std::string McmStore::hotkeyGameKey(const model::Hotkey& hotkey)
    {
        const auto* notes = keyNotes(hotkey);
        return notes ? notes->game : std::string();
    }

    /**
     * What each hotkey the mod's rows have says of its bound key that something else has too, made for every hotkey at
     * once, as one is first asked for: a config spec's key binding (`shared`), and a control of the game (`game`), as MCM
     * has it.
     */
    const McmStore::KeyNotes* McmStore::keyNotes(const model::Hotkey& hotkey)
    {
        if (!_keyNotes) {
            auto& notes = _keyNotes.emplace();
            for (const auto& [mod, keybinds] : _keybinds) {
                for (const auto& bound : keybinds.ids()) {
                    const auto key = keybinds.key(bound);
                    if (!key || key->keyCode == 0) {
                        continue;
                    }
                    if (const auto holder = _keyBindingHolder ? _keyBindingHolder(*key) : std::nullopt) {
                        notes[{ mod, lowerText(bound) }].shared = std::format("Used by {}: {} too.", holder->modName, holder->name);
                    }
                    if (const auto control = mcm::gameControlOf(*key)) {
                        notes[{ mod, lowerText(bound) }].game = std::format("Also the game's {}.", *control);
                    }
                }
            }
        }
        const auto found = _keyNotes->find({ modOf(hotkey), lowerText(hotkey.id) });
        return found != _keyNotes->end() ? &found->second : nullptr;
    }

    /**
     * The mod a hotkey row is of, by its name in small letters: the one it names, else the mod that is selected.
     */
    std::string McmStore::modOf(const model::Hotkey& hotkey) const
    {
        return lowerText(hotkey.modName.empty() ? _modName : hotkey.modName);
    }

    /**
     * The hotkeys of the mod a hotkey row is of, as they were read as the mod was selected. None with no mod selected.
     */
    const McmKeybinds* McmStore::keybindsOf(const model::Hotkey& hotkey) const
    {
        const auto found = _keybinds.find(modOf(hotkey));
        return found != _keybinds.end() ? &found->second : nullptr;
    }

    /**
     * Whether a key was picked for a hotkey, which waits for a Save.
     */
    bool McmStore::isHotkeyDirty(const model::Hotkey& hotkey) const
    {
        return pickedKey(modOf(hotkey), hotkey.id) != _pickedKeys.end();
    }

    /**
     * Picks a key for a hotkey of the mod that is selected, or of the mod its row names, which waits for a Save: no key
     * clears it, and the key it is bound to makes it clean again. A key picked for another hotkey moves to this one, which
     * takes it last, and the other has its own key again. It ends the last Save, as a set does. False for a hotkey that is not available.
     */
    bool McmStore::setHotkey(const model::Hotkey& hotkey, const model::HotkeyKey key)
    {
        const auto* keybinds = keybindsOf(hotkey);
        const auto bound = keybinds ? keybinds->key(hotkey.id) : std::nullopt;
        if (!bound) {
            return false;
        }
        auto mod = modOf(hotkey);
        auto id = lowerText(hotkey.id);
        std::erase_if(_pickedKeys, [&](const PickedKey& picked) {
            return (picked.mod == mod && picked.id == id) || (key.keyCode != 0 && picked.key == key);
        });
        if (key != *bound) {
            const auto* mcmId = keybinds->mcmId(hotkey.id);
            auto holder = key.keyCode != 0 ? mcm::keyHolder(key) : std::nullopt;
            auto shared = key.keyCode != 0 && !holder && _keyBindingHolder ? _keyBindingHolder(key) : std::nullopt;
            _pickedKeys.push_back({ .mod = std::move(mod),
                .id = std::move(id),
                .key = key,
                .holder = std::move(holder),
                .shared = std::move(shared),
                .refused = false,
                .mcmId = mcmId ? *mcmId : hotkey.id,
                .mcmModName = keybinds->modName() });
        }
        _lastSave.reset();
        _saveFailure.clear();
        return true;
    }

    /**
     * Takes back the key picked for a hotkey, so it has its own key again. It ends the last Save, as a discard does.
     */
    void McmStore::discardHotkey(const model::Hotkey& hotkey)
    {
        if (const auto picked = pickedKey(modOf(hotkey), hotkey.id); picked != _pickedKeys.end()) {
            _pickedKeys.erase(picked);
            _lastSave.reset();
            _saveFailure.clear();
        }
    }

    /**
     * The name of the key a hotkey is bound to, which it has again as the key picked for it is taken back. None for a
     * hotkey with no key picked.
     */
    std::optional<std::string> McmStore::savedHotkey(const model::Hotkey& hotkey)
    {
        const auto* keybinds = keybindsOf(hotkey);
        const auto* name = keybinds ? keybinds->find(hotkey.id) : nullptr;
        return name && isHotkeyDirty(hotkey) ? std::optional(*name) : std::nullopt;
    }

    /**
     * The key picked for a hotkey, by its mod's name and its id in any letter case.
     */
    std::vector<McmStore::PickedKey>::iterator McmStore::pickedKey(const std::string_view mod, const std::string_view id)
    {
        return std::ranges::find_if(_pickedKeys, [mod = lowerText(mod), id = lowerText(id)](const PickedKey& picked) {
            return picked.mod == mod && picked.id == id;
        });
    }

    std::vector<McmStore::PickedKey>::const_iterator McmStore::pickedKey(const std::string_view mod, const std::string_view id) const
    {
        return std::ranges::find_if(_pickedKeys, [mod = lowerText(mod), id = lowerText(id)](const PickedKey& picked) {
            return picked.mod == mod && picked.id == id;
        });
    }

    /**
     * Why a key picked for a hotkey of the mod has the warning mark: what it takes the key from. Empty for a key that was
     * free.
     */
    std::string McmStore::heldBy(const PickedKey& picked) const
    {
        const auto holder = holderOf(picked.mod, picked.id, picked.key, picked.holder);
        if (!holder && picked.shared) {
            return std::format("Used by {}: {} too. Save binds it anyway.", picked.shared->modName, picked.shared->name);
        }
        if (!holder) {
            return {};
        }
        return holder->game ? std::format("Used by the game: {}. Save binds it anyway.", holder->name) : std::format("Held by {}. Save takes the key from it.", holder->name);
    }

    /**
     * What a key would take from if it were picked for a hotkey of the mod, as MCM's menu asks before it binds it: a
     * control of the game, or another hotkey, of any mod. None for a free key and for no key.
     */
    std::optional<model::HotkeyHolder> McmStore::hotkeyHolder(const model::Hotkey& hotkey, const model::HotkeyKey key)
    {
        if (key.keyCode == 0) {
            return std::nullopt;
        }
        const auto holder = mcm::keyHolder(key);
        if (!holder && _keyBindingHolder) {
            return _keyBindingHolder(key);
        }
        return holderOf(modOf(hotkey), lowerText(hotkey.id), key, holder);
    }

    /**
     * What MCM's holder of a key is to a hotkey, by its mod and id in small letters: a control of the game, which keeps the
     * key too, or another hotkey, by its description, or by its mod and id with none. None for no holder, the hotkey
     * itself, and another hotkey with another key picked in the session, which lets the key go.
     */
    std::optional<model::HotkeyHolder> McmStore::holderOf(const std::string_view mod, const std::string_view id, const model::HotkeyKey key,
        const std::optional<KeyHolder>& holder) const
    {
        if (!holder) {
            return std::nullopt;
        }
        const auto keyText = keyName(key.keyCode, key.modifiers);
        if (holder->game) {
            return model::HotkeyHolder{ .game = true, .name = holder->name, .modName = holder->modName, .keyName = keyText };
        }
        const bool itself = lowerText(holder->modName) == mod && lowerText(holder->id) == id;
        if (itself || pickedKey(holder->modName, holder->id) != _pickedKeys.end()) {
            return std::nullopt;
        }
        auto name = !holder->name.empty() ? holder->name : std::format("{}: {}", holder->modName, holder->id);
        return model::HotkeyHolder{ .game = false, .name = std::move(name), .modName = holder->modName, .keyName = keyText };
    }

    /**
     * Runs the action of a button, as MCM's menu does for a press on it: a `CallFunction` and a
     * `CallGlobalFunction` call their function, which Papyrus runs on its own time, so nothing is known of
     * how it ends.
     * Returns false for a row with no action, for an action the store does not run, and for a function whose
     * form or script is not in the game.
     */
    model::ActionResult McmStore::run(const model::Action& action)
    {
        const auto* call = std::get_if<model::CallFunction>(&action);
        return { .ran = call && callFunction(*call), .failed = false, .message = {} };
    }

    /**
     * Makes a change of a setting, as MCM's menu does: its value is written, then the action of its row runs and the
     * scripts are told. A ModSetting written is kept for the pause menu's events of the next Save. Returns false for a
     * value that is not written, as of a global or a property that is no longer in the game: nothing else is done.
     */
    bool McmStore::change(const model::Setting& setting, const model::Value& value)
    {
        if (!write(setting, value)) {
            logger::warn("A change of '{}' of '{}' is not written: {} is not in the game", setting.text, _modName, storageName(setting));
            return false;
        }
        written(setting, value);
        const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage);
        if (const auto* text = modSetting ? _modSettings.find(modSetting->name) : nullptr) {
            _modSettingsWritten.insert_or_assign(modSetting->name, *text);
        }
        return true;
    }

    /**
     * Writes a value where the setting's storage says. Returns false for a value that is not written: one of
     * a storage the store does not write, or of a global or a property that is not in the game.
     * A ModSetting that is in neither of MCM's files is held here while its mod is selected, as MCM's menu
     * holds it: MCM has only those of its files, and sets no other.
     */
    bool McmStore::write(const model::Setting& setting, const model::Value& value)
    {
        if (std::holds_alternative<model::NoStorage>(setting.storage)) {
            _held.insert_or_assign(&setting, value);
            return true;
        }
        if (const auto* global = std::get_if<model::GlobalStorage>(&setting.storage)) {
            const auto number = typedValue(model::StoredType::Float, value);
            if (number && setGlobal(*global, std::get<float>(*number))) {
                logger::debug("Set the global {:X} of {} to {} ('{}')", global->formId, global->plugin, std::get<float>(*number), setting.text);
                return true;
            }
        }
        if (const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage)) {
            if (!_modSettings.find(modSetting->name)) {
                // MCM sets no such ModSetting, and its menu keeps the value while it is open
                _held.insert_or_assign(&setting, value);
                logger::debug("Held the ModSetting {} of '{}', which is in neither of MCM's files ('{}')", modSetting->name, _modName, setting.text);
                return true;
            }
            const auto typed = typedValue(modSetting->type, value);
            return typed && _modSettings.set(modSetting->name, *typed);
        }
        if (const auto* property = std::get_if<model::PropertyStorage>(&setting.storage)) {
            const auto typed = typedValue(property->type, value);
            if (typed && setProperty(*property, *typed)) {
                _propertyWrites.insert_or_assign(&setting, PropertyWrite{ .value = *typed });
                logger::debug("Set the property {} of the form {:X} of {} ('{}')", property->name, property->formId, property->plugin, setting.text);
                return true;
            }
        }
        return false;
    }

    /**
     * The value a setting has once a value is written to its storage, as the storage keeps it and the row reads
     * it: a bool of a choice is its first option or its second, and a whole number of a slider the nearest one.
     * None for a value its storage does not keep, as a text for a number, and for a storage the store does not
     * write.
     */
    std::optional<model::Value> McmStore::readBack(const model::Setting& setting, const model::Value& value) const
    {
        if (std::holds_alternative<model::GlobalStorage>(setting.storage)) {
            const auto number = typedValue(model::StoredType::Float, value);
            return number ? fromNumber(setting, std::get<float>(*number)) : std::nullopt;
        }
        if (const auto* modSetting = std::get_if<model::ModSettingStorage>(&setting.storage)) {
            const auto typed = typedValue(modSetting->type, value);
            if (!typed || keepsText(setting)) {
                return typed;
            }
            const auto number = toNumber(*typed);
            return number ? fromNumber(setting, *number) : std::nullopt;
        }
        if (const auto* property = std::get_if<model::PropertyStorage>(&setting.storage)) {
            const auto typed = typedValue(property->type, value);
            auto read = typed ? propertyValue(setting, *property, typed) : model::StoredValue{};
            return read.available ? std::optional(std::move(read.value)) : std::nullopt;
        }
        return std::nullopt;
    }

    /**
     * What follows the write of a value, in the order of MCM's menu: the action of its row runs with the value,
     * and then the scripts are told that the setting changed, with the name of the mod and the id of the row,
     * for a row that has one in its config.
     */
    void McmStore::written(const model::Setting& setting, const model::Value& value) const
    {
        if (const auto* call = std::get_if<model::CallFunction>(&setting.action)) {
            auto filled = *call;
            for (const auto& argument : filled.valueArguments) {
                filled.arguments[argument.place] = filledArgument(argument, value);
            }
            filled.valueArguments.clear();
            callFunction(filled);
        }
        if (!setting.sourceId.empty()) {
            sendEvent("OnMCMSettingChange", { _modName, setting.sourceId });
            sendEvent("OnMCMSettingChange|" + _modName, { _modName, setting.sourceId });
        }
    }
}
