#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "GameActions.h"
#include "GameValues.h"
#include "McmGameTexts.h"
#include "McmKeybindCalls.h"
#include "McmKeybinds.h"
#include "McmModSettings.h"
#include "model/ChoiceOptions.h"
#include "model/ConfigDefinition.h"
#include "model/Store.h"

namespace mods_config::mcm
{
    // What the store does in the game is in files of their own, which the unit tests do not compile: they
    // link their own in place of each, so the store is tested with no game.

    // Sends an event of MCM's menu to the scripts that wait for it, with the texts their function takes.
    // The mod's is in McmEvents.cpp, which calls the scripts of the game, and the tests' in
    // tests/linked/TestEvents.cpp, which keeps what is sent.
    void sendEvent(const std::string& event, const std::vector<std::string>& arguments = {});

    // Tells the game's listeners of its menus that the pause menu opened and then closed, which it did not: a
    // DLL reads its MCM file as the pause menu closes, which MCM's menu is in. The mod's is in McmEvents.cpp,
    // and the tests' in tests/linked/TestEvents.cpp, which keeps the two events as sent.
    void sendPauseMenuEvents();

    /**
     * The store of an MCM mod: a value is read from where its storage says, and a change is written there as it
     * is made, as MCM's menu writes it, with the action of its row and MCM's event. A setting the player changed is
     * dirty while its value is not the one its session started with, or the last Save kept: Save keeps it, and
     * Discard writes that value back the same way.
     * A setting with no storage is held here, from the value a setting has with none, while its mod is selected,
     * and is never dirty, as nothing writes it.
     * A ModSetting is read from MCM's files as its mod is selected, and the player's file again as another
     * of its pages is shown, as a script can set one. It is written through MCM. It alone has a default: the
     * value of the mod's own file.
     * The key of a hotkey is read from MCM's files then too, of the mod or of the one its row names. A key the player
     * picks for one waits for a Save, unlike a setting's change, as MCM binds it then: a hotkey with a picked key is
     * dirty, and Discard takes it back.
     * A choice that reads its options in the game, from a FormList or a property of a script, reads them as
     * its mod is selected and again as another of its pages is shown, as MCM's menu does.
     * A global is read and written with `getGlobal` and `setGlobal`, and a property of a script with
     * `getProperty` and `setProperty`. Papyrus runs a property's setter on its own time, so a property that is set
     * reads as the value it was set to until its script has it, for `PROPERTY_WAIT_FRAMES` frames at most.
     * It sends the events MCM's menu sends, so a script acts on this menu as on MCM's: the menu opened and
     * closed, a mod shown and left, and a setting changed. A Save tells them that the menu closed and opened
     * again, so a script that applies its values as MCM's menu closes applies the saved ones. So does a minimize and
     * the Restore after it, and a Revert after a minimize; while minimized, a Save or a Revert tells them only that
     * it closed. They are sent with `sendEvent`. After a Save of a
     * session that wrote a ModSetting, the pause menu is told as opened and closed, with `sendPauseMenuEvents`,
     * once MCM's file has what it wrote: `frameUpdate` waits for it.
     * The `CallFunction` and the `CallGlobalFunction` of a button are run with `callFunction`, and so are
     * the ones of a value row, as its value is written, with the value in their arguments.
     */
    class McmStore : public model::Store
    {
    public:
        // how many frames the pause menu's events wait at most for MCM's file to have what a Save wrote
        static constexpr int PAUSE_MENU_WAIT_FRAMES = 300;

        // how many frames a property of a script that was set is read as the value it was set to at most, while its
        // script does not have it yet
        static constexpr int PROPERTY_WAIT_FRAMES = 90;

        explicit McmStore(std::filesystem::path mcmFolder = {});

        void menuOpened();
        void menuClosed();
        void menuMinimized();
        void menuRestored();
        void frameUpdate();

        void open(const model::Mod& mod) override;
        void close() override;
        void pageShown() override;

        void readTexts(model::Mod& mod) override
        {
            readGameTexts(mod);
        }

        model::StoredValue value(const model::Setting& setting) override;
        model::StoredValue valueById(std::string_view id) override;
        bool set(const model::Setting& setting, const model::Value& value) override;
        std::optional<model::Value> defaultValue(const model::Setting& setting) override;

        const std::vector<model::Option>& options(const model::Setting& setting) const override
        {
            return _options.of(setting);
        }

        bool isDirty(const model::Setting& setting) const override;

        std::size_t dirtyCount() const override;

        // but for the MCM Hotkeys entry, whose rows are hotkeys, which wait for a Save, and its switch, which is written at once
        bool writesChangesAtOnce() const override
        {
            return !_hotkeysEntry;
        }

        // a value that is no value of its setting is not set
        std::size_t invalidCount() const override
        {
            return 0;
        }

        // an MCM config does not say when a change takes effect
        std::optional<model::Applies> applies(const model::Setting&) const override
        {
            return model::Applies::Unknown;
        }

        std::size_t dirtyRestartCount() const override
        {
            return 0;
        }

        std::optional<std::size_t> lastSave() const override
        {
            return _lastSave;
        }

        std::size_t savedRestartCount(const model::Mod&) const override
        {
            return 0;
        }

        std::expected<void, std::string> save() override;

        // a Save of a setting writes nothing, as it is written at once: one fails as MCM refuses a key it binds
        std::string_view saveFailure() const override
        {
            return _saveFailure;
        }

        void discard() override;
        void discard(const model::Setting& setting) override;
        std::optional<model::Value> savedValue(const model::Setting& setting) override;
        void startFrame() override;
        model::StoredValue hotkey(const model::Hotkey& hotkey) override;
        bool isHotkeyDirty(const model::Hotkey& hotkey) const override;
        bool setHotkey(const model::Hotkey& hotkey, model::HotkeyKey key) override;
        std::optional<model::HotkeyHolder> hotkeyHolder(const model::Hotkey& hotkey, model::HotkeyKey key) override;
        std::string hotkeyGameKey(const model::Hotkey& hotkey) override;

        // what else holds a key, which MCM does not know of: a config spec's key binding
        void setKeyBindingHolder(std::function<std::optional<model::HotkeyHolder>(model::HotkeyKey)> holder)
        {
            _keyBindingHolder = std::move(holder);
        }

        // the MCM Hotkeys entry's switch of the hotkeys that have a key alone: what the config has, read as the entry is
        // selected, and what writes the config as the switch is set, at once
        void setBoundOnlySwitch(std::function<bool()> read, std::function<void(bool)> write)
        {
            _readBoundOnly = std::move(read);
            _writeBoundOnly = std::move(write);
        }

        void discardHotkey(const model::Hotkey& hotkey) override;
        std::optional<std::string> savedHotkey(const model::Hotkey& hotkey) override;
        model::ActionResult run(const model::Action& action) override;

    private:
        // a setting the player changed, with the value it had before, in the type of its row
        struct Change
        {
            const model::Setting* setting;
            model::Value baseline;
        };

        // a key the player picked for a hotkey, by the hotkey's mod and id in small letters, which waits for a Save, what
        // MCM had it bound to as it was picked, and whether MCM refused to bind it at the last Save
        struct PickedKey
        {
            std::string mod;
            std::string id;
            model::HotkeyKey key;
            std::optional<KeyHolder> holder;

            // a config spec's key binding that keeps the key too, where MCM has nothing on it
            std::optional<model::HotkeyHolder> shared;
            bool refused = false;

            // the hotkey's id and its mod's name as its keybinds.json has them, which MCM's calls take
            std::string mcmId;
            std::string mcmModName;
        };

        bool bindPicked(const PickedKey& picked) const;

        std::string modOf(const model::Hotkey& hotkey) const;
        const McmKeybinds* keybindsOf(const model::Hotkey& hotkey) const;
        std::vector<PickedKey>::iterator pickedKey(std::string_view mod, std::string_view id);
        std::vector<PickedKey>::const_iterator pickedKey(std::string_view mod, std::string_view id) const;
        std::string heldBy(const PickedKey& picked) const;
        std::optional<model::HotkeyHolder> holderOf(std::string_view mod, std::string_view id, model::HotkeyKey key, const std::optional<KeyHolder>& holder) const;

        model::StoredValue stored(const model::Setting& setting);
        std::vector<const model::Setting*> colorParts(const model::ColorPartsStorage& storage) const;
        std::optional<model::Value> readBack(const model::Setting& setting, const model::Value& value) const;
        bool change(const model::Setting& setting, const model::Value& value);
        bool write(const model::Setting& setting, const model::Value& value);
        void written(const model::Setting& setting, const model::Value& value) const;
        void waitForPauseMenu();
        void reapplyReverted();
        void sendReopened();

        // MCM's folder, which is `Data\MCM` in the game. With none no ModSetting is available
        std::filesystem::path _mcmFolder;

        // the name of the mod that is selected, as MCM has it. Empty with none
        std::string _modName;

        // the mod that is selected is the MCM Hotkeys entry, with its switch of the hotkeys that have a key alone
        bool _hotkeysEntry = false;
        bool _boundOnly = false;
        std::function<bool()> _readBoundOnly;
        std::function<void(bool)> _writeBoundOnly;
        std::optional<model::StoredValue> hotkeysEntryValue(std::string_view id) const;

        // the ModSettings of the mod that is selected, as MCM's files had them when they were last read, with
        // those that were set since
        McmModSettings _modSettings;

        // the hotkeys of the mod that is selected and of each mod its hotkey rows name, with the key of each as MCM's files
        // had it when it was, by the mod's name in small letters
        std::map<std::string, McmKeybinds, std::less<>> _keybinds;

        // the options of the choices of the mod that is selected
        model::ChoiceOptions _options;

        // the settings of the mod that is selected, by their ids
        std::map<std::string, const model::Setting*, std::less<>> _settings;

        // the color kept in sliders of its own that each of its parts is of, of the mod that is selected
        std::unordered_map<const model::Setting*, const model::Setting*> _colorOfPart;

        // the values of the settings with no storage that were set, of the mod that is selected
        std::unordered_map<const model::Setting*, model::Value> _held;

        /**
         * A property of a script a change set: the value it was set to, as its storage keeps it, and how many frames
         * more it is answered in place of the script's, as Papyrus runs the property's setter on its own time.
         */
        struct PropertyWrite
        {
            model::Value value;
            int framesLeft = PROPERTY_WAIT_FRAMES;
        };

        // the properties of the mod that is selected that were set and whose script may not have the value yet
        std::unordered_map<const model::Setting*, PropertyWrite> _propertyWrites;

        // the settings of the mod that is selected that the player changed, in the order each was last changed:
        // Discard sets them back in the reverse of it
        std::vector<Change> _changes;

        // the keys the player picked for hotkeys of the mod that is selected, of any mod they are of, in the order they were
        // picked
        std::vector<PickedKey> _pickedKeys;
        std::function<std::optional<model::HotkeyHolder>(model::HotkeyKey)> _keyBindingHolder;

        /**
         * What a hotkey says of its bound key that something else has too: a config spec's key binding's warning, and the
         * game's note.
         */
        struct KeyNotes
        {
            std::string shared;
            std::string game;
        };

        // the notes of each hotkey of the mod whose key something else has, by its mod and id in small letters, made as one
        // is first asked for, and again as the mod is read or saved
        std::optional<std::map<std::pair<std::string, std::string>, KeyNotes>> _keyNotes;

        std::string sharedKey(const model::Hotkey& hotkey);
        const KeyNotes* keyNotes(const model::Hotkey& hotkey);

        // why the last Save did not bind every picked key, until the next change, Save or Discard. Empty with none
        std::string _saveFailure;

        // the text MCM writes for each ModSetting the session wrote since its last Save, by its name, which the
        // pause menu's events of the next Save wait for
        std::map<std::string, std::string, std::less<>> _modSettingsWritten;

        // the last Save, until the next change or Discard: none of its changes takes effect after a restart that
        // the store knows of
        std::optional<std::size_t> _lastSave;

        // the menu is minimized: the scripts were told that it closed, and are told that it opened as it is shown again
        bool _minimized = false;

        // a minimize had the scripts apply changes of the session, until its Save or end: a Revert has them apply the
        // values it sets back
        bool _changesApplied = false;

        /**
         * The ModSettings Saves wrote whose pause menu's events wait for MCM to write them: the text MCM writes for
         * each, by its player's file, and how many frames more they wait.
         */
        struct PauseMenuWait
        {
            std::map<std::filesystem::path, std::map<std::string, std::string, std::less<>>> files;
            int framesLeft = PAUSE_MENU_WAIT_FRAMES;
        };

        // none while no Save waits for them. It outlives the session, as MCM writes after the mod is left
        std::optional<PauseMenuWait> _pauseMenuWait;
    };
}
