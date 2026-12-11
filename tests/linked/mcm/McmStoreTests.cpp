#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "TestActions.h"
#include "TestEvents.h"
#include "TestFiles.h"
#include "TestGlobals.h"
#include "TestKeybinds.h"
#include "TestProperties.h"
#include "core/common/CommonUtils.h"
#include "mcm/McmLoader.h"
#include "mcm/McmStore.h"
#include "model/Conditions.h"
#include "model/ConfigDefinition.h"

using namespace mods_config;
using mcm::McmStore;
using model::SettingType;
using test_actions::TestActions;
using test_events::TestEvents;
using test_globals::TestGlobals;
using test_properties::TestProperties;
using Type = model::ModSettingStorage::Type;

namespace
{
    using Events = std::vector<std::string>;

    constexpr auto PLUGIN = "MyMod.esp";

    model::Setting settingOf(const SettingType type, model::Storage storage, model::ValueOptions valueOptions = {})
    {
        return { .type = type, .text = "A setting", .help = {}, .valueOptions = std::move(valueOptions), .storage = std::move(storage) };
    }

    model::Setting globalSetting(const SettingType type, const std::uint32_t formId, model::ValueOptions valueOptions = {})
    {
        return settingOf(type, model::GlobalStorage{ .plugin = PLUGIN, .formId = formId }, std::move(valueOptions));
    }

    model::Setting modSetting(const SettingType type, std::string name, const Type valueType)
    {
        return settingOf(type, model::ModSettingStorage{ .name = std::move(name), .type = valueType });
    }

    /**
     * Globals with one of each number a test reads: 0x800 is 1, 0x801 is 0, 0x802 is 2.5 and 0x803 is 2.
     */
    TestGlobals someGlobals()
    {
        TestGlobals globals;
        globals.values = { { { PLUGIN, 0x800 }, 1.0f }, { { PLUGIN, 0x801 }, 0.0f }, { { PLUGIN, 0x802 }, 2.5f }, { { PLUGIN, 0x803 }, 2.0f } };
        return globals;
    }

    model::Setting propertySetting(const SettingType type, std::string name, const Type valueType)
    {
        return settingOf(type, model::PropertyStorage{ .plugin = PLUGIN, .formId = 0x800, .script = {}, .name = std::move(name), .type = valueType });
    }

    /**
     * Properties of the form 0x800 with one of each type a script keeps: `bOn` is on, `fStrength` is 1.3,
     * `iMode` is 2 and `sName` is a text.
     */
    TestProperties someProperties()
    {
        TestProperties properties;
        properties.values = {
            { { PLUGIN, 0x800, "", "bOn" }, true },
            { { PLUGIN, 0x800, "", "fStrength" }, 1.3f },
            { { PLUGIN, 0x800, "", "iMode" }, 2 },
            { { PLUGIN, 0x800, "", "sName" }, "Sanctuary Hills"s },
        };
        return properties;
    }
}

TEST_CASE("McmStore: a switcher of a global is on at 1, and off at any other number")
{
    auto globals = someGlobals();
    McmStore store;

    const auto on = store.value(globalSetting(SettingType::Switcher, 0x800));
    CHECK(on.available);
    CHECK(on.value == model::Value(true));
    CHECK(store.value(globalSetting(SettingType::Switcher, 0x801)).value == model::Value(false));

    // as MCM's own menu has it
    CHECK(store.value(globalSetting(SettingType::Switcher, 0x803)).value == model::Value(false));
}

TEST_CASE("McmStore: a switcher is written to its global as 1 and 0 as it is set, and a Save keeps it")
{
    auto globals = someGlobals();
    McmStore store;
    const auto setting = globalSetting(SettingType::Switcher, 0x801);

    CHECK(store.set(setting, true));
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 1.0f));
    CHECK(store.value(setting).value == model::Value(true));
    CHECK(store.isDirty(setting));
    CHECK(store.save().has_value());
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 1.0f));
    CHECK_FALSE(store.isDirty(setting));

    CHECK(store.set(setting, false));
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 0.0f));
    CHECK(store.value(setting).value == model::Value(false));
}

TEST_CASE("McmStore: a choice is written to its global as the place of its option")
{
    auto globals = someGlobals();
    McmStore store;
    const auto setting = globalSetting(SettingType::Dropdown, 0x801, { .options = { { .value = 0, .text = "Low" }, { .value = 1, .text = "High" } } });

    CHECK(store.set(setting, setting.valueOptions.options[1].value));
    CHECK(store.save().has_value());
    CHECK(globals.values.at({ PLUGIN, 0x801 }) == 1.0f);
    CHECK(store.value(setting).value == model::Value(1));
}

TEST_CASE("McmStore: a change is written as it is made, a value set back is no change, and Discard writes the changes back")
{
    auto globals = someGlobals();
    McmStore store;
    const auto on = globalSetting(SettingType::Switcher, 0x801);
    const auto strength = globalSetting(SettingType::Slider, 0x802);

    CHECK(store.dirtyCount() == 0);
    CHECK_FALSE(store.lastSave());
    CHECK(store.set(on, true));
    CHECK(store.set(strength, 1.5f));
    CHECK(store.dirtyCount() == 2);
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 1.0f));

    // set back to the value of its global
    CHECK(store.set(strength, 2.5f));
    CHECK_FALSE(store.isDirty(strength));
    CHECK(store.dirtyCount() == 1);

    store.discard();
    CHECK(store.dirtyCount() == 0);
    CHECK(store.value(on).value == model::Value(false));
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 0.0f));

    // a Save, which says it wrote no change that takes effect after a restart, until the next change
    CHECK(store.set(on, true));
    CHECK(store.save().has_value());
    CHECK(store.lastSave() == 0u);
    CHECK(store.set(strength, 1.5f));
    CHECK_FALSE(store.lastSave());
}

TEST_CASE("McmStore: a setting's own Discard writes back its change alone, and its saved value is the one it had before")
{
    auto globals = someGlobals();
    McmStore store;
    const auto on = globalSetting(SettingType::Switcher, 0x801);
    const auto strength = globalSetting(SettingType::Slider, 0x802);

    CHECK(store.set(on, true));
    CHECK(store.set(strength, 1.5f));
    CHECK(store.savedValue(on) == model::Value(false));
    CHECK(store.savedValue(strength) == model::Value(2.5f));

    // the value it had before the first change
    CHECK(store.set(strength, 2.0f));
    CHECK(store.savedValue(strength) == model::Value(2.5f));

    store.discard(strength);
    CHECK_FALSE(store.isDirty(strength));
    CHECK(store.value(strength).value == model::Value(2.5f));
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x802 }), 2.5f));
    CHECK_FALSE(store.savedValue(strength));
    CHECK(store.isDirty(on));
    CHECK(store.dirtyCount() == 1);
}

TEST_CASE("McmStore: a change whose global a script sets back to the value it had before is no change any more")
{
    auto globals = someGlobals();
    McmStore store;
    const auto on = globalSetting(SettingType::Switcher, 0x801);
    const auto strength = globalSetting(SettingType::Slider, 0x802);
    CHECK(store.set(on, true));
    CHECK(store.set(strength, 1.5f));

    globals.values[{ PLUGIN, 0x801 }] = 0.0f;
    globals.values[{ PLUGIN, 0x802 }] = 2.0f;
    store.startFrame();
    CHECK_FALSE(store.isDirty(on));

    // one whose global the script set to another value stays a change, which Discard writes back
    CHECK(store.isDirty(strength));
    CHECK(store.value(strength).value == model::Value(2.0f));
    store.discard();
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x802 }), 2.5f));
}

TEST_CASE("McmStore: Discard writes back the changes whose global is in the game, and a Save does not fail")
{
    auto globals = someGlobals();
    TestEvents events;
    McmStore store;
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    auto on = globalSetting(SettingType::Switcher, 0x801);
    on.sourceId = "bOn";
    const auto strength = globalSetting(SettingType::Slider, 0x802);
    CHECK(store.set(on, true));
    CHECK(store.set(strength, 1.5f));
    events.sent.clear();

    globals.values.erase({ PLUGIN, 0x802 });
    store.discard();
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 0.0f));
    CHECK_FALSE(globals.values.contains({ PLUGIN, 0x802 }));
    CHECK(store.dirtyCount() == 0);
    CHECK(events.sent == Events{ "OnMCMSettingChange(MyMod, bOn)", "OnMCMSettingChange|MyMod(MyMod, bOn)" });

    CHECK(store.set(on, true));
    CHECK(store.save().has_value());
    CHECK(store.saveFailure().empty());
}

TEST_CASE("McmStore: a change runs the action of its row and sends its event as it is made, and Discard does in the reverse order")
{
    auto globals = someGlobals();
    TestEvents events;
    TestActions actions;
    model::Mod mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} };
    auto first = globalSetting(SettingType::Switcher, 0x801);
    first.sourceId = "bFirst";
    first.action = model::CallFunction{ .plugin = PLUGIN, .formId = 0x800, .script = {}, .function = "First", .arguments = {}, .valueArguments = {} };
    mod.frontPage.items.emplace_back(first);
    auto second = globalSetting(SettingType::Slider, 0x802);
    second.sourceId = "fSecond";
    model::Page page;
    page.name = "Second";
    page.items.emplace_back(second);
    mod.pages.push_back(std::move(page));
    McmStore store;
    store.open(mod);
    const auto& firstSetting = std::get<model::Setting>(mod.frontPage.items[0]);
    const auto& secondSetting = std::get<model::Setting>(mod.pages[0].items[0]);
    events.sent.clear();

    CHECK(store.set(secondSetting, 1.5f));
    CHECK(events.sent == Events{ "OnMCMSettingChange(MyMod, fSecond)", "OnMCMSettingChange|MyMod(MyMod, fSecond)" });
    CHECK(store.set(firstSetting, true));
    REQUIRE(actions.called.size() == 1);
    CHECK(actions.called[0].function == "First");
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 1.0f));

    // a Save writes nothing and runs nothing: it tells the scripts that the menu closed and opened again
    events.sent.clear();
    CHECK(store.save().has_value());
    CHECK(events.sent == Events{ "OnMCMClose", "OnMCMOpen" });
    CHECK(actions.called.size() == 1);
    CHECK(store.dirtyCount() == 0);

    // the second row is changed again after the first, so Discard sets it back first, and the first after it
    CHECK(store.set(secondSetting, 1.0f));
    CHECK(store.set(firstSetting, false));
    CHECK(store.set(secondSetting, 2.0f));
    events.sent.clear();
    actions.called.clear();
    store.discard();
    CHECK(
        events.sent ==
        Events{ "OnMCMSettingChange(MyMod, fSecond)", "OnMCMSettingChange|MyMod(MyMod, fSecond)", "OnMCMSettingChange(MyMod, bFirst)", "OnMCMSettingChange|MyMod(MyMod, bFirst)" });
    REQUIRE(actions.called.size() == 1);
    CHECK(actions.called[0].function == "First");
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x801 }), 1.0f));
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x802 }), 1.5f));
    CHECK(store.dirtyCount() == 0);
}

TEST_CASE("McmStore: a value is read from its global every time, as another can change it")
{
    auto globals = someGlobals();
    McmStore store;
    const auto setting = globalSetting(SettingType::Switcher, 0x801);
    REQUIRE(store.value(setting).value == model::Value(false));

    globals.values[{ PLUGIN, 0x801 }] = 1.0f;
    CHECK(store.value(setting).value == model::Value(true));
}

TEST_CASE("McmStore: a slider has the number of its global, and a choice the option at that place")
{
    auto globals = someGlobals();
    McmStore store;

    CHECK(store.value(globalSetting(SettingType::Slider, 0x802)).value == model::Value(2.5f));
    CHECK(store.value(globalSetting(SettingType::Stepper, 0x803)).value == model::Value(2));
    CHECK(store.value(globalSetting(SettingType::Dropdown, 0x801)).value == model::Value(0));

    // a text is kept in no global
    CHECK_FALSE(store.value(globalSetting(SettingType::TextInput, 0x800)).available);
}

TEST_CASE("McmStore: a global that is not in the game is not available, with the reason")
{
    auto globals = someGlobals();
    McmStore store;
    const auto setting = globalSetting(SettingType::Switcher, 0x1234);

    const auto value = store.value(setting);
    CHECK_FALSE(value.available);
    CHECK(value.value == model::Value(false));
    CHECK(value.reason == "Not available: the global 1234 of MyMod.esp is not in the game.");

    CHECK_FALSE(store.set(setting, true));
    CHECK_FALSE(globals.values.contains({ PLUGIN, 0x1234 }));
}

TEST_CASE("McmStore: a setting with no storage is held while its mod is selected, from the value it has with none, and is never dirty")
{
    auto globals = someGlobals();
    TestActions actions;
    McmStore store;
    const auto switcher = settingOf(SettingType::Switcher, model::NoStorage{});
    const auto slider = settingOf(SettingType::Slider, model::NoStorage{}, { .min = 0.5f, .max = 2.0f, .step = 0.1f, .options = {} });
    const auto stepper = settingOf(SettingType::Stepper, model::NoStorage{}, { .options = { { .value = 0, .text = "Low" }, { .value = 1, .text = "High" } } });

    CHECK(store.value(switcher).available);
    CHECK(store.value(switcher).value == model::Value(false));
    CHECK(store.value(slider).value == model::Value(0.5f));
    CHECK(store.value(stepper).value == model::Value(0));

    CHECK(store.set(switcher, true));
    CHECK(store.value(switcher).value == model::Value(true));
    CHECK_FALSE(store.isDirty(switcher));
    CHECK(store.dirtyCount() == 0);
    // each setting has its own
    CHECK(store.value(settingOf(SettingType::Switcher, model::NoStorage{})).value == model::Value(false));

    // nothing writes it, so its action runs as it is set
    auto withAction = settingOf(SettingType::Switcher, model::NoStorage{});
    withAction.action = model::CallFunction{ .plugin = PLUGIN, .formId = 0x800, .script = {}, .function = "Unfold", .arguments = {}, .valueArguments = {} };
    CHECK(store.set(withAction, true));
    CHECK(actions.called.size() == 1);

    // the mod is selected again
    store.open({});
    CHECK(store.value(switcher).value == model::Value(false));
}

TEST_CASE("McmStore: a value of a storage the menu does not read is not available, and is not set")
{
    auto globals = someGlobals();
    McmStore store;
    const auto setting = settingOf(SettingType::Switcher, model::UnknownStorage{ .type = "PropertyValueColor" });

    const auto value = store.value(setting);
    CHECK_FALSE(value.available);
    CHECK(value.reason.empty());
    CHECK_FALSE(store.set(setting, true));
    CHECK_FALSE(store.value(setting).available);
}

TEST_CASE("McmStore: a property of a script is read every time, in the type its script keeps it in")
{
    auto properties = someProperties();
    McmStore store;

    const auto on = store.value(propertySetting(SettingType::Switcher, "bOn", Type::Bool));
    CHECK(on.available);
    CHECK(on.value == model::Value(true));
    CHECK(store.value(propertySetting(SettingType::Slider, "fStrength", Type::Float)).value == model::Value(1.3f));
    CHECK(store.value(propertySetting(SettingType::Dropdown, "iMode", Type::Int)).value == model::Value(2));
    CHECK(store.value(propertySetting(SettingType::TextInput, "sName", Type::String)).value == model::Value("Sanctuary Hills"s));

    // a slider of a whole number, a text input of a number, and a bool that is on at any number but 0
    CHECK(store.value(propertySetting(SettingType::Slider, "iMode", Type::Int)).value == model::Value(2.0f));
    CHECK(store.value(propertySetting(SettingType::TextInput, "iMode", Type::Int)).value == model::Value("2"s));
    CHECK(store.value(propertySetting(SettingType::Switcher, "iMode", Type::Bool)).value == model::Value(true));
    CHECK(store.value(propertySetting(SettingType::Switcher, "iMode", Type::Int)).value == model::Value(false));

    // a script changes it
    properties.values[{ PLUGIN, 0x800, "", "bOn" }] = false;
    CHECK(store.value(propertySetting(SettingType::Switcher, "bOn", Type::Bool)).value == model::Value(false));
}

TEST_CASE("McmStore: a property of a script is written as it is set, in the type of its row")
{
    auto properties = someProperties();
    McmStore store;

    const auto on = propertySetting(SettingType::Switcher, "bOn", Type::Bool);
    const auto strength = propertySetting(SettingType::Slider, "fStrength", Type::Float);
    const auto name = propertySetting(SettingType::TextInput, "sName", Type::String);
    CHECK(store.set(on, false));
    CHECK(store.set(strength, 0.5f));
    CHECK(store.set(name, "Diamond City"s));
    CHECK(properties.values.at({ PLUGIN, 0x800, "", "bOn" }) == model::Value(false));
    CHECK(properties.values.at({ PLUGIN, 0x800, "", "fStrength" }) == model::Value(0.5f));
    CHECK(properties.values.at({ PLUGIN, 0x800, "", "sName" }) == model::Value("Diamond City"s));

    // a slider of a whole number is written as the nearest one
    const auto mode = propertySetting(SettingType::Slider, "iMode", Type::Int);
    CHECK(store.set(mode, 6.6f));
    CHECK(store.value(mode).value == model::Value(7.0f));
    CHECK(properties.values.at({ PLUGIN, 0x800, "", "iMode" }) == model::Value(7));

    // a text for a number is not written
    CHECK_FALSE(store.set(propertySetting(SettingType::TextInput, "fStrength", Type::Float), "strong"s));
    CHECK(properties.values.at({ PLUGIN, 0x800, "", "fStrength" }) == model::Value(0.5f));
}

TEST_CASE("McmStore: a property whose setter runs late reads as the value it was set to, and stays a change")
{
    auto properties = someProperties();
    properties.late = true;
    McmStore store;
    const auto mode = propertySetting(SettingType::Dropdown, "iMode", Type::Int);

    // the script does not have it yet, frames start, and it is still the change
    CHECK(store.set(mode, 1));
    CHECK(store.value(mode).value == model::Value(1));
    store.startFrame();
    store.startFrame();
    CHECK(store.value(mode).value == model::Value(1));
    CHECK(store.isDirty(mode));

    // the setter runs: the script's value is read again
    properties.runSetters();
    store.startFrame();
    properties.values[{ PLUGIN, 0x800, "", "iMode" }] = 3;
    CHECK(store.value(mode).value == model::Value(3));
    CHECK(store.isDirty(mode));

    // a setter that keeps another value is read after PROPERTY_WAIT_FRAMES: back at the baseline it is no change
    CHECK(store.set(mode, 4));
    properties.values[{ PLUGIN, 0x800, "", "iMode" }] = 2;
    for (int frame = 1; frame < McmStore::PROPERTY_WAIT_FRAMES; ++frame) {
        store.startFrame();
    }
    CHECK(store.value(mode).value == model::Value(4));
    store.startFrame();
    CHECK(store.value(mode).value == model::Value(2));
    CHECK_FALSE(store.isDirty(mode));
}

TEST_CASE("McmStore: a property that is not in the game is not available, with the reason, and neither is a text for a number")
{
    auto properties = someProperties();
    McmStore store;

    const auto missing = propertySetting(SettingType::Switcher, "bMissing", Type::Bool);
    const auto value = store.value(missing);
    CHECK_FALSE(value.available);
    CHECK(value.value == model::Value(false));
    CHECK(value.reason == "Not available: the property bMissing of the form 800 of MyMod.esp is not in the game.");
    CHECK_FALSE(store.set(missing, true));
    CHECK_FALSE(properties.values.contains({ PLUGIN, 0x800, "", "bMissing" }));

    // the property of another script of the form
    auto ofScript = propertySetting(SettingType::Switcher, "bOn", Type::Bool);
    std::get<model::PropertyStorage>(ofScript.storage).script = "MyMod:Other";
    CHECK_FALSE(store.value(ofScript).available);

    const auto noNumber = store.value(propertySetting(SettingType::Slider, "sName", Type::Float));
    CHECK_FALSE(noNumber.available);
    CHECK(noNumber.reason == "Not available: the property sName of the form 800 of MyMod.esp is a text, which is no number.");
}

TEST_CASE("McmStore: a ModSetting is read from the mod's defaults, and from the player's file over them")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\r\nbOn=1\r\nfStrength=1.0\r\niMode=1\r\nsName=Sanctuary Hills\r\n[Other]\r\nbOn=0\r\n");
    mcm.write("Settings/MyMod.ini", "[Main]\r\nfStrength=1.300000\r\n");
    mcm.write("Settings/Another.ini", "[Main]\r\nbOn=0\r\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    const auto on = store.value(modSetting(SettingType::Switcher, "bOn:Main", Type::Bool));
    CHECK(on.available);
    CHECK(on.value == model::Value(true));
    CHECK(store.value(modSetting(SettingType::Switcher, "bOn:Other", Type::Bool)).value == model::Value(false));
    CHECK(store.value(modSetting(SettingType::Slider, "fStrength:Main", Type::Float)).value == model::Value(1.3f));
    CHECK(store.value(modSetting(SettingType::Dropdown, "iMode:Main", Type::Int)).value == model::Value(1));
    CHECK(store.value(modSetting(SettingType::TextInput, "sName:Main", Type::String)).value == model::Value("Sanctuary Hills"s));

    // a slider of a whole number, and a text input of a number
    CHECK(store.value(modSetting(SettingType::Slider, "iMode:Main", Type::Int)).value == model::Value(1.0f));
    CHECK(store.value(modSetting(SettingType::TextInput, "iMode:Main", Type::Int)).value == model::Value("1"s));
}

TEST_CASE("McmStore: a ModSetting is read as MCM reads its files")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "\xEF\xBB\xBF; a comment\nbBefore=1\n\n  [Main]  \n  bOn = 1 \n;bOff=1\nbTrue=true\nbEmpty=\niPart=7.5 or so\nno key\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    CHECK(store.value(modSetting(SettingType::Switcher, "bOn:Main", Type::Bool)).value == model::Value(true));

    // a bool is off at 0 alone
    CHECK(store.value(modSetting(SettingType::Switcher, "bTrue:Main", Type::Bool)).value == model::Value(true));
    CHECK(store.value(modSetting(SettingType::Switcher, "bEmpty:Main", Type::Bool)).value == model::Value(true));

    // a number is read up to what is no part of it
    CHECK(store.value(modSetting(SettingType::Stepper, "iPart:Main", Type::Int)).value == model::Value(7));

    // a comment, a key before the first section, and a name in another letter case are not read: off, as
    // MCM has a ModSetting that is in no file
    CHECK(store.value(modSetting(SettingType::Switcher, "bOff:Main", Type::Bool)).value == model::Value(false));
    CHECK(store.value(modSetting(SettingType::Switcher, "bBefore:Main", Type::Bool)).value == model::Value(false));
    CHECK(store.value(modSetting(SettingType::Switcher, "bon:main", Type::Bool)).value == model::Value(false));
}

TEST_CASE("McmStore: a ModSetting that is in neither file is what MCM reads for it, and one that is no number is not available")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nfStrength=strong\nsName=Sanctuary Hills\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    // off, -1 for a number, which is no option of a choice, and an empty text
    const auto missing = store.value(modSetting(SettingType::Switcher, "bMissing:Main", Type::Bool));
    CHECK(missing.available);
    CHECK(missing.value == model::Value(false));
    CHECK(store.value(modSetting(SettingType::Dropdown, "iMissing:Main", Type::Int)).value == model::Value(-1));
    CHECK(store.value(modSetting(SettingType::Slider, "fMissing:Main", Type::Float)).value == model::Value(-1.0f));
    CHECK(store.value(modSetting(SettingType::TextInput, "sMissing:Main", Type::String)).value == model::Value(""s));

    const auto noNumber = store.value(modSetting(SettingType::Slider, "fStrength:Main", Type::Float));
    CHECK_FALSE(noNumber.available);
    CHECK(noNumber.reason == "Not available: the ModSetting fStrength:Main is 'strong' in MCM's files, which is no number.");

    // a slider of a text
    CHECK_FALSE(store.value(modSetting(SettingType::Slider, "sName:Main", Type::String)).available);

    // a mod with no files, and a store with no folder of MCM
    store.open({ .name = "Another", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK(store.value(modSetting(SettingType::TextInput, "sName:Main", Type::String)).value == model::Value(""s));
    McmStore noFolder;
    noFolder.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK(noFolder.value(modSetting(SettingType::TextInput, "sName:Main", Type::String)).value == model::Value(""s));
}

TEST_CASE("McmStore: a ModSetting is read as its mod is selected, and from the player's file again as another of its pages is shown")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nbOn=0\nfStrength=1.0\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    const auto on = modSetting(SettingType::Switcher, "bOn:Main", Type::Bool);
    const auto strength = modSetting(SettingType::Slider, "fStrength:Main", Type::Float);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    REQUIRE(store.value(on).value == model::Value(false));

    // MCM writes the player's file as a script sets the value
    mcm.write("Settings/MyMod.ini", "[Main]\nbOn=1\n");
    CHECK(store.value(on).value == model::Value(false));
    store.pageShown();
    CHECK(store.value(on).value == model::Value(true));

    // over the mod's defaults, in place of what was read before
    mcm.write("Settings/MyMod.ini", "[Main]\nfStrength=1.300000\n");
    store.pageShown();
    CHECK(store.value(on).value == model::Value(false));
    CHECK(store.value(strength).value == model::Value(1.3f));

    // a change has its value at once, and is read again as MCM writes it: a test has no MCM, so it writes the file
    CHECK(store.set(on, true));
    CHECK(store.value(on).value == model::Value(true));
    mcm.write("Settings/MyMod.ini", "[Main]\nfStrength=1.300000\nbOn=1\n");
    store.pageShown();
    store.startFrame();
    CHECK(store.value(on).value == model::Value(true));
    CHECK(store.isDirty(on));

    // a ModSetting that is held is in neither file, and is kept
    const auto missing = modSetting(SettingType::Switcher, "bMissing:Main", Type::Bool);
    CHECK(store.set(missing, true));
    store.pageShown();
    CHECK(store.value(missing).value == model::Value(true));
}

TEST_CASE("McmStore: a ModSetting that is set has the value at once, as the type MCM keeps it in")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nbOn=0\nfStrength=1.0\niMode=0\niCount=1\nbChoice=0\nsName=Sanctuary Hills\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    const auto on = modSetting(SettingType::Switcher, "bOn:Main", Type::Bool);
    const auto strength = modSetting(SettingType::Slider, "fStrength:Main", Type::Float);
    const auto mode = modSetting(SettingType::Dropdown, "iMode:Main", Type::Int);
    CHECK(store.set(on, true));
    CHECK(store.set(strength, 1.3f));
    CHECK(store.set(mode, 2));
    CHECK(store.value(on).value == model::Value(true));
    CHECK(store.value(strength).value == model::Value(1.3f));
    CHECK(store.value(mode).value == model::Value(2));

    // a slider of a whole number has the nearest one, and a choice of a bool is on at any option but the first
    const auto count = modSetting(SettingType::Slider, "iCount:Main", Type::Int);
    const auto choice = modSetting(SettingType::Stepper, "bChoice:Main", Type::Bool);
    const auto name = modSetting(SettingType::TextInput, "sName:Main", Type::String);
    CHECK(store.set(count, 6.6f));
    CHECK(store.set(choice, 2));
    CHECK(store.set(name, "Diamond City"s));
    CHECK(store.value(count).value == model::Value(7.0f));
    CHECK(store.value(choice).value == model::Value(1));
    CHECK(store.value(name).value == model::Value("Diamond City"s));
}

TEST_CASE("McmStore: a ModSetting MCM does not have is held while its mod is selected, and a value of another kind is not set")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nfStrength=1.0\nsName=Sanctuary Hills\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    // MCM has the ModSettings of its files alone, and its menu holds another, as Sim Settlements 2 has a
    // switcher that shows a group. It is held at once, never waits for a Save, and is off again as the mod is
    // selected again
    TestEvents events;
    auto missing = modSetting(SettingType::Switcher, "bMissing:Main", Type::Bool);
    missing.sourceId = "bMissing:Main";
    CHECK(store.set(missing, true));
    CHECK(store.value(missing).value == model::Value(true));
    CHECK_FALSE(store.isDirty(missing));
    CHECK(store.dirtyCount() == 0);
    CHECK(events.sent == Events{ "OnMCMSettingChange(MyMod, bMissing:Main)", "OnMCMSettingChange|MyMod(MyMod, bMissing:Main)" });
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK(store.value(missing).value == model::Value(false));

    // a text for a number, and a number for a text
    CHECK_FALSE(store.set(modSetting(SettingType::TextInput, "fStrength:Main", Type::Float), "strong"s));
    CHECK_FALSE(store.set(modSetting(SettingType::Slider, "sName:Main", Type::String), 2.0f));
    CHECK(store.value(modSetting(SettingType::Slider, "fStrength:Main", Type::Float)).value == model::Value(1.0f));
}

TEST_CASE("McmStore: a text input that takes a number has the text of its number, as MCM's menu shows it")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nfStrength=3.1400\nfTiny=0.0000004\niCount=42\nsWord=strong\n");
    auto globals = someGlobals();
    auto properties = someProperties();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const auto field = [](model::Storage storage, const Type valueType) {
        auto setting = settingOf(SettingType::TextInput, std::move(storage));
        setting.valueType = valueType;
        return setting;
    };

    // a number has 6 decimals at most
    CHECK(store.value(field(model::ModSettingStorage{ .name = "fStrength:Main", .type = Type::Float }, Type::Float)).value == model::Value("3.14"s));
    CHECK(store.value(field(model::ModSettingStorage{ .name = "fTiny:Main", .type = Type::Float }, Type::Float)).value == model::Value("0"s));
    CHECK(store.value(field(model::ModSettingStorage{ .name = "iCount:Main", .type = Type::Int }, Type::Int)).value == model::Value("42"s));
    CHECK_FALSE(store.value(field(model::ModSettingStorage{ .name = "sWord:Main", .type = Type::Float }, Type::Float)).available);
    CHECK(store.defaultValue(field(model::ModSettingStorage{ .name = "fStrength:Main", .type = Type::Float }, Type::Float)) == model::Value("3.14"s));

    // a global, a property of a script, and one kept nowhere, which is 0 until it is set
    CHECK(store.value(field(model::GlobalStorage{ .plugin = PLUGIN, .formId = 0x802 }, Type::Float)).value == model::Value("2.5"s));
    CHECK(store.value(field(model::GlobalStorage{ .plugin = PLUGIN, .formId = 0x802 }, Type::Int)).value == model::Value("2"s));
    CHECK(store.value(field(model::PropertyStorage{ .plugin = PLUGIN, .formId = 0x800, .script = {}, .name = "fStrength", .type = Type::Float }, Type::Float)).value ==
          model::Value("1.3"s));
    CHECK(store.value(field(model::NoStorage{}, Type::Int)).value == model::Value("0"s));
}

TEST_CASE("McmStore: a text input that takes a number is written as the number that is typed, and a text that is no number is not")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nfStrength=1.0\niCount=5\n");
    auto globals = someGlobals();
    TestEvents events;
    TestActions actions;
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const auto field = [](model::Storage storage, const Type valueType) {
        auto setting = settingOf(SettingType::TextInput, std::move(storage));
        setting.valueType = valueType;
        setting.sourceId = "field";
        return setting;
    };
    auto strength = field(model::ModSettingStorage{ .name = "fStrength:Main", .type = Type::Float }, Type::Float);
    strength.action = model::CallFunction{ .plugin = PLUGIN,
        .formId = 0x800,
        .script = {},
        .function = "SetStrength",
        .arguments = { 0.0f },
        .valueArguments = { { .place = 0, .text = "{value}", .type = Type::Float } } };
    const auto count = field(model::ModSettingStorage{ .name = "iCount:Main", .type = Type::Int }, Type::Int);
    events.sent.clear();

    // as MCM's menu shows it, and its action gets the number
    CHECK(store.set(strength, "12.50"s));
    CHECK(store.value(strength).value == model::Value("12.5"s));
    CHECK(store.set(count, "-7"s));
    CHECK(store.value(count).value == model::Value("-7"s));
    CHECK(store.save().has_value());
    REQUIRE(actions.called.size() == 1);
    CHECK(actions.called[0].arguments == std::vector<model::Value>{ 12.5f });

    // nothing is written, run or sent for a text that is no number of the field's type
    events.sent.clear();
    for (const auto* text : { "", "-", "1-2", "abc", "1e" }) {
        CHECK_FALSE(store.set(strength, std::string(text)));
    }
    CHECK_FALSE(store.set(count, "1.5"s));
    CHECK(store.value(strength).value == model::Value("12.5"s));
    CHECK(store.value(count).value == model::Value("-7"s));
    CHECK(actions.called.size() == 1);
    CHECK(events.sent.empty());

    // a global keeps it as a number
    const auto global = field(model::GlobalStorage{ .plugin = PLUGIN, .formId = 0x801 }, Type::Float);
    CHECK(store.set(global, "0.25"s));
    CHECK(store.save().has_value());
    CHECK(globals.values.at({ PLUGIN, 0x801 }) == 0.25f);
    CHECK(store.value(global).value == model::Value("0.25"s));
}

TEST_CASE("McmStore: a choice of files keeps the name of its file, and an empty text for None")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nsPreset=b.xml\n");
    auto properties = someProperties();
    TestActions actions;
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const model::ValueOptions files{ .options = { { .value = ""s, .text = "None" }, { .value = "A.xml"s, .text = "A.xml" }, { .value = "b.xml"s, .text = "b.xml" } } };

    // a ModSetting, which has its default from the mod's file
    auto preset = settingOf(SettingType::Dropdown, model::ModSettingStorage{ .name = "sPreset:Main", .type = Type::String }, files);
    preset.action = model::CallFunction{ .plugin = PLUGIN,
        .formId = 0x800,
        .script = {},
        .function = "Load",
        .arguments = { ""s, ""s },
        .valueArguments = { { .place = 0, .text = "{value}", .type = Type::String }, { .place = 1, .text = "Loading {value}!", .type = Type::String } } };
    CHECK(store.value(preset).available);
    CHECK(store.value(preset).value == model::Value("b.xml"s));
    CHECK(store.defaultValue(preset) == model::Value("b.xml"s));
    CHECK(store.set(preset, "A.xml"s));
    CHECK(store.value(preset).value == model::Value("A.xml"s));
    CHECK(store.save().has_value());
    CHECK(store.set(preset, ""s));
    CHECK(store.value(preset).value == model::Value(""s));
    CHECK(store.save().has_value());

    // the action of the row has the name of the file in its arguments
    REQUIRE(actions.called.size() == 2);
    CHECK(actions.called[0].arguments == std::vector<model::Value>{ "A.xml"s, "Loading A.xml!"s });

    // a property of a script, whose name is no file: no option is chosen
    const auto name = settingOf(SettingType::Dropdown, model::PropertyStorage{ .plugin = PLUGIN, .formId = 0x800, .script = {}, .name = "sName", .type = Type::String }, files);
    CHECK(store.value(name).value == model::Value("Sanctuary Hills"s));
    CHECK(store.set(name, "b.xml"s));
    CHECK(store.save().has_value());
    CHECK(properties.values.at({ PLUGIN, 0x800, "", "sName" }) == model::Value("b.xml"s));

    // one that is kept nowhere is at None
    CHECK(store.value(settingOf(SettingType::Dropdown, model::NoStorage{}, files)).value == model::Value(""s));
}

TEST_CASE("McmStore: a choice reads its options in the game as its mod is selected and as another page is shown, and is not available while its list is not in the game")
{
    auto globals = someGlobals();
    TestProperties lists;
    lists.lists[{ PLUGIN, 0x900, "", "" }] = { "Sanctuary", "Red Rocket" };
    lists.lists[{ PLUGIN, 0x800, "MyMod:Config", "Names" }] = { "Nate", "Nora" };
    model::Mod mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} };
    mod.frontPage.items.push_back(globalSetting(SettingType::Dropdown, 0x800, { .gameOptions = model::GameOptions{ .plugin = PLUGIN, .formId = 0x900 } }));
    mod.frontPage.items.push_back(
        globalSetting(SettingType::Stepper, 0x801, { .gameOptions = model::GameOptions{ .plugin = PLUGIN, .formId = 0x800, .script = "MyMod:Config", .property = "Names" } }));
    mod.frontPage.items.push_back(globalSetting(SettingType::Dropdown, 0x803, { .gameOptions = model::GameOptions{ .plugin = PLUGIN, .formId = 0x901 } }));
    const auto settingAt = [&mod](const std::size_t row) -> const model::Setting& {
        return std::get<model::Setting>(mod.frontPage.items[row]);
    };
    McmStore store;
    using Options = std::vector<model::Option>;

    // none until the mod is selected, and then each option has its place as its value, as MCM stores it
    CHECK(store.options(settingAt(0)).empty());
    store.open(mod);
    CHECK(store.options(settingAt(0)) == Options{ { 0, "Sanctuary" }, { 1, "Red Rocket" } });
    CHECK(store.options(settingAt(1)) == Options{ { 0, "Nate" }, { 1, "Nora" } });
    CHECK(store.value(settingAt(0)).value == model::Value(1));
    CHECK(store.set(settingAt(1), 1));
    CHECK(store.save().has_value());
    CHECK(globals.values.at({ PLUGIN, 0x801 }) == 1.0f);

    const auto missing = store.value(settingAt(2));
    CHECK_FALSE(missing.available);
    CHECK(missing.reason == "Not available: the FormList MyMod.esp|901 of its options is not in the game.");

    // a script can change its list, which is read again as another page is shown
    lists.lists[{ PLUGIN, 0x900, "", "" }].push_back("Abernathy Farm");
    CHECK(store.options(settingAt(0)).size() == 2);
    store.pageShown();
    CHECK(store.options(settingAt(0)).size() == 3);

    store.close();
    CHECK(store.options(settingAt(0)).empty());
}

TEST_CASE("McmModSettings: a ModSetting that is set has the text MCM writes to its file")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nbOn=0\nfStrength=1.0\niMode=0\nsName=Sanctuary Hills\n");
    mcm::McmModSettings settings;
    settings.load(mcm.path, "MyMod");

    CHECK(settings.set("bOn:Main", true));
    CHECK(settings.set("fStrength:Main", 1.3f));
    CHECK(settings.set("iMode:Main", 2));
    CHECK(settings.set("sName:Main", "Diamond City"s));
    CHECK(*settings.find("bOn:Main") == "1");
    CHECK(*settings.find("fStrength:Main") == "1.300000");
    CHECK(*settings.find("iMode:Main") == "2");
    CHECK(*settings.find("sName:Main") == "Diamond City");

    CHECK_FALSE(settings.set("bMissing:Main", true));
    CHECK_FALSE(settings.find("bMissing:Main"));
}

TEST_CASE("McmStore: the default of a ModSetting is the value of the mod's file, whatever the player's file has")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nbOn=1\nfStrength=1.0\niMode=1\nsName=Sanctuary Hills\nfWord=strong\n");
    mcm.write("Settings/MyMod.ini", "[Main]\nbOn=0\nfStrength=1.300000\nbPlayer=1\n");
    auto globals = someGlobals();
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    const auto on = modSetting(SettingType::Switcher, "bOn:Main", Type::Bool);
    const auto strength = modSetting(SettingType::Slider, "fStrength:Main", Type::Float);
    CHECK(store.value(on).value == model::Value(false));
    CHECK(store.defaultValue(on) == model::Value(true));
    CHECK(store.defaultValue(strength) == model::Value(1.0f));
    CHECK(store.defaultValue(modSetting(SettingType::Dropdown, "iMode:Main", Type::Int)) == model::Value(1));
    CHECK(store.defaultValue(modSetting(SettingType::TextInput, "sName:Main", Type::String)) == model::Value("Sanctuary Hills"s));

    // it stays as the value is set, to another and to the default
    CHECK(store.set(strength, 0.5f));
    CHECK(store.defaultValue(strength) == model::Value(1.0f));
    CHECK(store.set(strength, 1.0f));
    CHECK(store.value(strength).value == model::Value(1.0f));
    CHECK(store.defaultValue(strength) == model::Value(1.0f));

    // one the player's file has alone, one that is in neither file, and one whose default is no number
    CHECK(store.value(modSetting(SettingType::Switcher, "bPlayer:Main", Type::Bool)).available);
    CHECK_FALSE(store.defaultValue(modSetting(SettingType::Switcher, "bPlayer:Main", Type::Bool)));
    CHECK_FALSE(store.defaultValue(modSetting(SettingType::Switcher, "bMissing:Main", Type::Bool)));
    CHECK_FALSE(store.defaultValue(modSetting(SettingType::Slider, "fWord:Main", Type::Float)));

    // the mod that is left has none
    store.close();
    CHECK_FALSE(store.defaultValue(on));
}

TEST_CASE("McmStore: a global, a property of a script and a setting that is kept nowhere have no default")
{
    auto globals = someGlobals();
    auto properties = someProperties();
    McmStore store;
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    CHECK_FALSE(store.defaultValue(globalSetting(SettingType::Switcher, 0x800)));
    CHECK_FALSE(store.defaultValue(propertySetting(SettingType::Switcher, "bOn", Type::Bool)));
    CHECK_FALSE(store.defaultValue(settingOf(SettingType::Switcher, model::NoStorage{})));
}

TEST_CASE("McmStore: a hotkey has the key the player's file has for it, by the names of MCM's menu")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({
        // MCM's reader skips a comment
        "modName": "MyMod",
        "keybinds": [
            { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "CallFunction", "form": "MyMod.esp|800", "function": "Open" } },
            { "id": "Console", "desc": "A command", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
            { "id": "Mouse", "desc": "A button of the mouse", "action": { "type": "CallGlobalFunction", "script": "Debug", "function": "Trace" } },
            { "id": "Unnamed", "desc": "A key with no name", "action": { "type": "SendEvent", "form": "MyMod.esp|800" } },
            { "id": "TwoKeys", "desc": "Two keys", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
            { "id": "NoKey", "desc": "No key", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
        ]
    })");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [
        { "keycode": 116, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" },
        { "keycode": 96, "modifiers": 7, "modName": "mymod", "id": "console" },
        { "keycode": 260, "modifiers": 2, "modName": "MyMod", "id": "Mouse" },
        { "keycode": 290, "modifiers": 1, "modName": "MyMod", "id": "Unnamed" },
        { "keycode": 90, "modifiers": 0, "modName": "MyMod", "id": "TwoKeys" },
        { "keycode": 65, "modifiers": 4, "modName": "MyMod", "id": "TwoKeys" },
        { "keycode": 66, "modifiers": 0, "modName": "Another", "id": "NoKey" }
    ] })");
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const auto keyOf = [&store](std::string id) {
        const auto key = store.hotkey({ .id = std::move(id), .text = "A hotkey" });
        CHECK(key.available);
        CHECK(key.reason.empty());
        return std::get<std::string>(key.value);
    };

    CHECK(keyOf("OpenMenu") == "F5");
    // a mod and a hotkey are known in any letter case, and the keys that are held are in the order of MCM's menu
    CHECK(keyOf("Console") == "Ctrl-Alt-Shift-NumPad0");
    CHECK(keyOf("openmenu") == "F5");
    CHECK(keyOf("Mouse") == "Ctrl-Mouse5");
    // a key MCM's menu has no name for is its code
    CHECK(keyOf("Unnamed") == "Shift-Key 290");
    // the lower of two keys, as MCM's menu shows it
    CHECK(keyOf("TwoKeys") == "Alt-A");
    // the key of another mod's hotkey of that id is not this one's
    CHECK(keyOf("NoKey") == "None");
}

TEST_CASE("McmStore: a hotkey the mod's keybinds file does not have is not available, with the reason")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
        { "id": "NoAction", "desc": "With no action" },
        { "id": "OtherAction", "desc": "With an action MCM does not have", "action": { "type": "NoSuchAction" } },
        "not a hotkey"
    ] })");
    mcm.write("Config/Renamed/keybinds.json", R"({ "modName": "AnotherName", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcm.write("Config/Broken/keybinds.json", "{ not JSON");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [
        { "keycode": 116, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" },
        { "keycode": 117, "modifiers": 0, "modName": "MyMod", "id": "Missing" },
        { "keycode": 118, "modifiers": 0, "modName": "MyMod", "id": "NoAction" },
        { "keycode": 119, "modifiers": 0, "modName": "Renamed", "id": "OpenMenu" },
        { "keycode": 120, "modifiers": 0, "modName": "Broken", "id": "OpenMenu" },
        { "keycode": 121, "modifiers": 0, "modName": "NoFile", "id": "OpenMenu" }
    ] })");
    McmStore store(mcm.path);
    const auto open = [&store](std::string name) {
        store.open({ .name = std::move(name), .displayName = {}, .frontPage = {}, .pages = {} });
    };
    const auto reasonOf = [&store](std::string id) {
        const auto key = store.hotkey({ .id = std::move(id), .text = "A hotkey" });
        CHECK_FALSE(key.available);
        CHECK(key.value == model::Value("None"s));
        return key.reason;
    };

    // MCM binds no key to a hotkey the mod's file does not have, and drops the key the player's file has for it
    open("MyMod");
    CHECK(store.hotkey({ .id = "OpenMenu", .text = "A hotkey" }).available);
    CHECK(reasonOf("Missing") == "Not available: the hotkey Missing is not in the keybinds.json of the mod.");
    CHECK(reasonOf("NoAction") == "Not available: the hotkey NoAction is not in the keybinds.json of the mod.");
    CHECK(reasonOf("OtherAction") == "Not available: the hotkey OtherAction is not in the keybinds.json of the mod.");
    CHECK(reasonOf("") == "Not available: the hotkey has no id.");

    // a file that names another mod, one that is no JSON, and none
    for (const auto* mod : { "Renamed", "Broken", "NoFile" }) {
        open(mod);
        CHECK(reasonOf("OpenMenu") == "Not available: the hotkey OpenMenu is not in the keybinds.json of the mod.");
    }

    // and with no mod selected, and with no folder of MCM
    store.close();
    CHECK_FALSE(store.hotkey({ .id = "OpenMenu", .text = "A hotkey" }).available);
    McmStore noFolder;
    noFolder.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK_FALSE(noFolder.hotkey({ .id = "OpenMenu", .text = "A hotkey" }).available);
}

TEST_CASE("McmStore: the key of a hotkey is read as its mod is selected, and with no player's file it has none")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    const model::Mod mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} };
    const model::Hotkey hotkey{ .id = "OpenMenu", .text = "Open the menu" };
    McmStore store(mcm.path);
    store.open(mod);
    CHECK(store.hotkey(hotkey).available);
    CHECK(store.hotkey(hotkey).value == model::Value("None"s));

    // MCM writes the file as its own menu closes
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [{ "keycode": 71, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" }] })");
    CHECK(store.hotkey(hotkey).value == model::Value("None"s));
    store.open(mod);
    CHECK(store.hotkey(hotkey).value == model::Value("G"s));

    // a file of a version MCM does not read has no keys
    mcm.write("Settings/Keybinds.json", R"({ "version": 0, "keybinds": [{ "keycode": 71, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" }] })");
    store.open(mod);
    CHECK(store.hotkey(hotkey).value == model::Value("None"s));
}

TEST_CASE("McmStore: a key picked for a hotkey waits for a Save, and Discard takes it back")
{
    const test_keybinds::TestKeybinds mcmKeys;
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
        { "id": "Other", "desc": "Another", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [{ "keycode": 71, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" }] })");
    const model::Hotkey openMenu{ .id = "OpenMenu", .text = "Open the menu" };
    const model::Hotkey other{ .id = "Other", .text = "Another" };
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const auto keyOf = [&store](const model::Hotkey& hotkey) {
        return std::get<std::string>(store.hotkey(hotkey).value);
    };

    // a picked key is shown, dirty, and counted
    CHECK(store.setHotkey(openMenu, { .keyCode = 72, .modifiers = 2 }));
    CHECK(keyOf(openMenu) == "Ctrl-H");
    CHECK(store.isHotkeyDirty(openMenu));
    CHECK(store.savedHotkey(openMenu) == "G");
    CHECK(store.dirtyCount() == 1);
    CHECK_FALSE(store.isHotkeyDirty(other));
    CHECK_FALSE(store.savedHotkey(other));

    // its own key makes it clean, in any letter case of its id
    CHECK(store.setHotkey({ .id = "openmenu", .text = {} }, { .keyCode = 71, .modifiers = 0 }));
    CHECK_FALSE(store.isHotkeyDirty(openMenu));
    CHECK(keyOf(openMenu) == "G");

    // no key clears it
    CHECK(store.setHotkey(openMenu, {}));
    CHECK(keyOf(openMenu) == "None");
    store.discardHotkey(openMenu);
    CHECK(keyOf(openMenu) == "G");
    CHECK(store.dirtyCount() == 0);

    // a key picked for another of its hotkeys moves to the one that takes it last
    CHECK(store.setHotkey(other, { .keyCode = 74, .modifiers = 0 }));
    CHECK(store.setHotkey(openMenu, { .keyCode = 74, .modifiers = 0 }));
    CHECK(keyOf(openMenu) == "J");
    CHECK(keyOf(other) == "None");
    CHECK_FALSE(store.isHotkeyDirty(other));

    // a hotkey that is not available takes none
    CHECK_FALSE(store.setHotkey({ .id = "Missing", .text = {} }, { .keyCode = 75, .modifiers = 0 }));

    // Discard takes back every picked key, and so does the end of the session
    CHECK(store.setHotkey(other, { .keyCode = 75, .modifiers = 0 }));
    CHECK(store.dirtyCount() == 2);
    store.discard();
    CHECK(store.dirtyCount() == 0);
    CHECK(keyOf(openMenu) == "G");
    CHECK(store.setHotkey(other, { .keyCode = 75, .modifiers = 0 }));
    store.close();
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK_FALSE(store.isHotkeyDirty(other));
}

TEST_CASE("McmStore: a key picked for a hotkey that a config spec's key binding holds, and MCM does not, is bound anyway")
{
    const test_keybinds::TestKeybinds mcmKeys;
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [{ "keycode": 71, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" }] })");
    mcmKeys.held[{ .keyCode = 76, .modifiers = 0 }] = { .game = false, .modName = "Another", .id = "Lamp", .name = "Another: the lamp" };
    const model::Hotkey openMenu{ .id = "OpenMenu", .text = "Open the menu" };
    McmStore store(mcm.path);
    store.setKeyBindingHolder([](const model::HotkeyKey key) -> std::optional<model::HotkeyHolder> {
        if (key.keyCode != 71 && key.keyCode != 76 && key.keyCode != 90) {
            return std::nullopt;
        }
        return model::HotkeyHolder{ .game = false, .shared = true, .name = "Lantern", .modName = "Other Mod", .keyName = "Z" };
    });
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    // its bound key, which the key binding has too, is warned of while nothing is picked, and a control of the game is a
    // note of its help
    CHECK(store.hotkey(openMenu).reason == "Used by Other Mod: Lantern too.");
    CHECK(store.hotkeyGameKey(openMenu).empty());
    // MCM answers the hotkey's own key with the hotkey, so the game's control is read from the game's control map
    mcmKeys.held[{ .keyCode = 71, .modifiers = 0 }] = { .game = false, .modName = "MyMod", .id = "OpenMenu", .name = "Open the menu" };
    mcmKeys.gameControls[71] = "Grenade";
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK(store.hotkeyGameKey(openMenu) == "Also the game's Grenade.");

    const auto shared = store.hotkeyHolder(openMenu, { .keyCode = 90, .modifiers = 0 });
    REQUIRE(shared);
    CHECK(shared->shared);
    CHECK(shared->name == "Lantern");
    REQUIRE(store.setHotkey(openMenu, { .keyCode = 90, .modifiers = 0 }));
    CHECK(store.hotkey(openMenu).reason == "Used by Other Mod: Lantern too. Save binds it anyway.");

    // MCM's own holder comes first, as MCM takes the key from it
    const auto mcmHolder = store.hotkeyHolder(openMenu, { .keyCode = 76, .modifiers = 0 });
    REQUIRE(mcmHolder);
    CHECK_FALSE(mcmHolder->shared);
    CHECK(mcmHolder->name == "Another: the lamp");
}

TEST_CASE("McmStore: a key picked for a hotkey that MCM holds says what for: another hotkey, or a control of the game")
{
    const test_keybinds::TestKeybinds mcmKeys;
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
        { "id": "Other", "desc": "My other hotkey", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [{ "keycode": 71, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" }] })");
    mcmKeys.held[{ .keyCode = 76, .modifiers = 1 }] = { .game = false, .modName = "Another", .id = "Lamp", .name = "Another: the lamp" };
    mcmKeys.held[{ .keyCode = 77, .modifiers = 0 }] = { .game = false, .modName = "NoDesc", .id = "Undescribed", .name = {} };
    mcmKeys.held[{ .keyCode = 78, .modifiers = 0 }] = { .game = false, .modName = "mymod", .id = "other", .name = "My other hotkey" };
    mcmKeys.held[{ .keyCode = 116, .modifiers = 0 }] = { .game = true, .modName = "Fallout4.esm", .id = {}, .name = "Quicksave" };
    const model::Hotkey openMenu{ .id = "OpenMenu", .text = "Open the menu" };
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const auto reasonFor = [&](const model::HotkeyKey key) {
        REQUIRE(store.setHotkey(openMenu, key));
        return store.hotkey(openMenu).reason;
    };

    CHECK(reasonFor({ .keyCode = 76, .modifiers = 1 }) == "Held by Another: the lamp. Save takes the key from it.");
    CHECK(reasonFor({ .keyCode = 76, .modifiers = 0 }).empty());
    // a hotkey with no description is named by its mod and id
    CHECK(reasonFor({ .keyCode = 77, .modifiers = 0 }) == "Held by NoDesc: Undescribed. Save takes the key from it.");
    // a control of the game keeps the key, as MCM binds it anyway
    CHECK(reasonFor({ .keyCode = 116, .modifiers = 0 }) == "Used by the game: Quicksave. Save binds it anyway.");
    // one of the mod's own, until a key is picked for it too, which lets this one go
    CHECK(reasonFor({ .keyCode = 78, .modifiers = 0 }) == "Held by My other hotkey. Save takes the key from it.");
    REQUIRE(store.setHotkey({ .id = "Other", .text = {} }, { .keyCode = 79, .modifiers = 0 }));
    CHECK(store.hotkey(openMenu).reason.empty());
    // MCM's own key of the hotkey is no other's
    mcmKeys.held[{ .keyCode = 80, .modifiers = 0 }] = { .game = false, .modName = "MyMod", .id = "OpenMenu", .name = "Open the menu" };
    CHECK(reasonFor({ .keyCode = 80, .modifiers = 0 }).empty());

    // what a key would take from, asked before it is picked, with the key's name
    const auto game = store.hotkeyHolder(openMenu, { .keyCode = 116, .modifiers = 0 });
    REQUIRE(game);
    CHECK(game->game);
    CHECK(game->name == "Quicksave");
    CHECK(game->keyName == "F5");
    const auto other = store.hotkeyHolder(openMenu, { .keyCode = 76, .modifiers = 1 });
    REQUIRE(other);
    CHECK_FALSE(other->game);
    CHECK(other->name == "Another: the lamp");
    CHECK(other->modName == "Another");
    CHECK(other->keyName == "Shift-L");
    CHECK_FALSE(store.hotkeyHolder(openMenu, { .keyCode = 75, .modifiers = 0 }));
    CHECK_FALSE(store.hotkeyHolder(openMenu, {}));
    CHECK_FALSE(store.hotkeyHolder(openMenu, { .keyCode = 80, .modifiers = 0 }));
}

TEST_CASE("McmStore: a Save binds the picked keys with MCM's own calls, as its menu makes them, and reads MCM's file again")
{
    const test_keybinds::TestKeybinds mcmKeys;
    const test_events::TestEvents events;
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
        { "id": "NoKeyYet", "desc": "With no key", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
        { "id": "ClearMe", "desc": "To clear", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [
        { "keycode": 71, "modifiers": 0, "modName": "MyMod", "id": "OpenMenu" },
        { "keycode": 74, "modifiers": 0, "modName": "MyMod", "id": "ClearMe" }
    ] })");
    mcmKeys.held[{ .keyCode = 76, .modifiers = 1 }] = { .game = false, .modName = "Another", .id = "Lamp", .name = "The lamp" };
    mcmKeys.noKey.insert("NoKeyYet");
    // MCM writes its file as OnMCMClose is called
    mcmKeys.onCommit = [&mcm] {
        mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [
            { "keycode": 76, "modifiers": 1, "modName": "MyMod", "id": "OpenMenu" },
            { "keycode": 75, "modifiers": 0, "modName": "MyMod", "id": "NoKeyYet" }
        ] })");
    };
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const model::Hotkey openMenu{ .id = "openmenu", .text = "Open the menu" };
    const model::Hotkey noKeyYet{ .id = "NoKeyYet", .text = "With no key" };
    const model::Hotkey clearMe{ .id = "ClearMe", .text = "To clear" };
    REQUIRE(store.setHotkey(openMenu, { .keyCode = 76, .modifiers = 1 }));
    REQUIRE(store.setHotkey(noKeyYet, { .keyCode = 75, .modifiers = 0 }));
    REQUIRE(store.setHotkey(clearMe, {}));

    CHECK(store.save());
    // the key is taken from whatever holds it first; a hotkey with no key, which RemapKeybind fails for, is set; ids
    // and the mod's name as the mod's keybinds.json has them
    CHECK(mcmKeys.calls == std::vector<std::string>{ "ClearKeybind(76, 1)",
                               "RemapKeybind(MyMod, OpenMenu, 76, 1)",
                               "ClearKeybind(75, 0)",
                               "RemapKeybind(MyMod, NoKeyYet, 75, 0)",
                               "SetKeybind(MyMod, NoKeyYet, 75, 0)",
                               "ClearKeybind(MyMod, ClearMe)",
                               "OnMCMClose" });
    CHECK(store.dirtyCount() == 0);
    CHECK(store.saveFailure().empty());
    CHECK(store.hotkey(openMenu).value == model::Value("Shift-L"s));
    CHECK(store.hotkey(noKeyYet).value == model::Value("K"s));
    CHECK(store.hotkey(clearMe).value == model::Value("None"s));
}

TEST_CASE("McmStore: a hotkey row that names another mod is that mod's hotkey, known by its mod and id")
{
    const test_keybinds::TestKeybinds mcmKeys;
    const test_events::TestEvents events;
    const test_files::TempFolder mcm;
    mcm.write("Config/First/keybinds.json", R"({ "modName": "First", "keybinds": [
        { "id": "Toggle", "desc": "Toggle the first", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcm.write("Config/Second/keybinds.json", R"({ "modName": "Second", "keybinds": [
        { "id": "Toggle", "desc": "Toggle the second", "action": { "type": "RunConsoleCommand", "command": "tcl" } }
    ] })");
    mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [
        { "keycode": 71, "modifiers": 0, "modName": "First", "id": "Toggle" },
        { "keycode": 72, "modifiers": 0, "modName": "Second", "id": "Toggle" }
    ] })");
    // MCM answers each bound key with its hotkey
    mcmKeys.held[{ .keyCode = 71, .modifiers = 0 }] = { .game = false, .modName = "First", .id = "Toggle", .name = "Toggle the first" };
    mcmKeys.held[{ .keyCode = 72, .modifiers = 0 }] = { .game = false, .modName = "Second", .id = "Toggle", .name = "Toggle the second" };
    mcmKeys.onCommit = [&mcm] {
        mcm.write("Settings/Keybinds.json", R"({ "version": 1, "keybinds": [
            { "keycode": 72, "modifiers": 0, "modName": "First", "id": "Toggle" },
            { "keycode": 73, "modifiers": 0, "modName": "Second", "id": "Toggle" }
        ] })");
    };
    const model::Hotkey first{ .id = "Toggle", .modName = "first", .text = "Toggle the first" };
    const model::Hotkey second{ .id = "Toggle", .modName = "Second", .text = "Toggle the second" };
    model::Mod mod{ .name = "Hotkeys", .displayName = {}, .frontPage = {}, .pages = {} };
    mod.frontPage.items.push_back(first);
    mod.frontPage.items.push_back(model::Group{ .text = "In a group", .items = { second } });
    McmStore store(mcm.path);
    store.open(mod);

    // each has its own mod's key, and a hotkey row naming a mod none of the rows name has none
    CHECK(store.hotkey(first).value == model::Value("G"s));
    CHECK(store.hotkey(second).value == model::Value("H"s));
    CHECK_FALSE(store.hotkey({ .id = "Toggle", .modName = "Third", .text = {} }).available);

    // a key picked for one is its alone
    REQUIRE(store.setHotkey(second, { .keyCode = 73, .modifiers = 0 }));
    CHECK(store.isHotkeyDirty(second));
    CHECK_FALSE(store.isHotkeyDirty(first));

    // the other's key, which that other lets go, as it has a key picked
    const auto held = store.hotkeyHolder(first, { .keyCode = 72, .modifiers = 0 });
    CHECK_FALSE(held);
    REQUIRE(store.setHotkey(first, { .keyCode = 72, .modifiers = 0 }));
    CHECK(store.hotkey(first).reason.empty());
    CHECK(store.dirtyCount() == 2);

    // the Save binds each to its own mod, and reads every mod's keys again
    CHECK(store.save());
    CHECK(mcmKeys.calls ==
          std::vector<std::string>{ "ClearKeybind(73, 0)", "RemapKeybind(Second, Toggle, 73, 0)", "ClearKeybind(72, 0)", "RemapKeybind(First, Toggle, 72, 0)", "OnMCMClose" });
    CHECK(store.dirtyCount() == 0);
    CHECK(store.hotkey(first).value == model::Value("H"s));
    CHECK(store.hotkey(second).value == model::Value("I"s));
}

TEST_CASE("McmStore: a key MCM refuses to bind at a Save stays picked, with why, and the Save says so")
{
    const test_keybinds::TestKeybinds mcmKeys;
    const test_events::TestEvents events;
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/keybinds.json", R"({ "modName": "MyMod", "keybinds": [
        { "id": "OpenMenu", "desc": "Open the menu", "action": { "type": "RunConsoleCommand", "command": "tgm" } },
        { "id": "Broken", "desc": "Of a form not in the game", "action": { "type": "RunConsoleCommand", "command": "tgm" } }
    ] })");
    mcmKeys.noKey.insert("Broken");
    mcmKeys.refused.insert("Broken");
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const model::Hotkey openMenu{ .id = "OpenMenu", .text = "Open the menu" };
    const model::Hotkey broken{ .id = "Broken", .text = "Broken" };
    REQUIRE(store.setHotkey(openMenu, { .keyCode = 72, .modifiers = 0 }));
    REQUIRE(store.setHotkey(broken, { .keyCode = 73, .modifiers = 0 }));

    const auto saved = store.save();
    REQUIRE_FALSE(saved);
    CHECK(saved.error() == "MCM did not bind 1 hotkey");
    CHECK(store.saveFailure() == "MCM did not bind 1 hotkey");
    // the other is bound, and MCM still writes its file
    CHECK_FALSE(store.isHotkeyDirty(openMenu));
    CHECK(store.isHotkeyDirty(broken));
    CHECK(store.dirtyCount() == 1);
    CHECK(store.hotkey(broken).reason == "MCM did not bind it at the Save: MCM's log says why.");
    CHECK(mcmKeys.calls.back() == "OnMCMClose");

    // a change ends the failure
    REQUIRE(store.setHotkey(broken, { .keyCode = 74, .modifiers = 0 }));
    CHECK(store.saveFailure().empty());
    CHECK(store.hotkey(broken).reason.empty());
}

TEST_CASE("McmStore: the hotkeys of the MCM showcase are in its keybinds file, but for the one that shows one that is not")
{
    const auto mods = mcm::loadConfigs(MODS_CONFIG_MCM_SHOWCASE_DIR);
    REQUIRE(mods.size() == 1);
    McmStore store(std::filesystem::path(MODS_CONFIG_MCM_SHOWCASE_DIR).parent_path());
    store.open(mods[0]);

    CHECK(store.hotkey({ .id = "TestHotkey", .text = {} }).available);
    CHECK(store.hotkey({ .id = "TestHotkeyA", .text = {} }).available);
    CHECK(store.hotkey({ .id = "TestHotkeyB", .text = {} }).available);
    CHECK_FALSE(store.hotkey({ .id = "TestHotkeyMissing", .text = {} }).available);
}

TEST_CASE("McmStore: a hidden switcher of the MCM showcase that is on shows the row of its group, and one that is off does not")
{
    const auto mods = mcm::loadConfigs(MODS_CONFIG_MCM_SHOWCASE_DIR);
    REQUIRE(mods.size() == 1);
    McmStore store(std::filesystem::path(MODS_CONFIG_MCM_SHOWCASE_DIR).parent_path());
    store.open(mods[0]);

    const auto page = std::ranges::find(mods[0].pages, "Buttons, text input and others", &model::Page::name);
    REQUIRE(page != mods[0].pages.end());
    const auto section = std::ranges::find_if(page->items, [](const model::Item& item) {
        const auto* group = std::get_if<model::Group>(&item);
        return group && group->text == "Hidden switchers";
    });
    REQUIRE(section != page->items.end());

    // the two hidden switchers, and the text row of the group of each
    const auto& rows = std::get<model::Group>(*section).items;
    REQUIRE(rows.size() == 4);
    CHECK_FALSE(model::holds(*std::get<model::Setting>(rows[0]).visibleWhen, &store));
    CHECK_FALSE(model::holds(*std::get<model::Setting>(rows[1]).visibleWhen, &store));
    CHECK(model::holds(*std::get<model::Text>(rows[2]).visibleWhen, &store));
    CHECK_FALSE(model::holds(*std::get<model::Text>(rows[3]).visibleWhen, &store));
}

TEST_CASE("McmStore: the ModSettings of the MCM showcase have the values of its settings file")
{
    const auto mods = mcm::loadConfigs(MODS_CONFIG_MCM_SHOWCASE_DIR);
    REQUIRE(mods.size() == 1);
    auto globals = someGlobals();
    McmStore store(std::filesystem::path(MODS_CONFIG_MCM_SHOWCASE_DIR).parent_path());
    store.open(mods[0]);

    CHECK(store.valueById("bSwitcher:Main").value == model::Value(true));
    CHECK(store.valueById("fSlider:Main").value == model::Value(50.0f));
    CHECK(store.valueById("iDropdown:Main").value == model::Value(1));
    CHECK(store.valueById("fTenth:Sliders").value == model::Value(1.3f));
    CHECK(store.valueById("iCount:Sliders").value == model::Value(5.0f));
    CHECK(store.valueById("bMissing:Switchers").value == model::Value(false));

    // the colors of its sliders, one with no alpha and one with
    CHECK(store.valueById("iColor:Sliders").value == model::Value("255,180,60"s));
    CHECK(store.valueById("iTint:Sliders").value == model::Value("90,160,255,160"s));
}

TEST_CASE("McmStore: a mod that is shown and left sends MCM's events of it")
{
    auto globals = someGlobals();
    TestEvents events;
    McmStore store;
    const model::Mod first{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} };
    const model::Mod second{ .name = "Other", .displayName = {}, .frontPage = {}, .pages = {} };

    store.menuOpened();
    store.open(first);
    CHECK(events.sent == Events{ "OnMCMOpen", "OnMCMMenuOpen", "OnMCMMenuOpen|MyMod" });

    // another mod: the one before it is left first
    events.sent.clear();
    store.open(second);
    CHECK(events.sent == Events{ "OnMCMMenuClose|MyMod", "OnMCMMenuOpen", "OnMCMMenuOpen|Other" });

    events.sent.clear();
    store.close();
    store.menuClosed();
    CHECK(events.sent == Events{ "OnMCMMenuClose|Other", "OnMCMClose" });

    // no mod is left with none shown
    events.sent.clear();
    store.close();
    CHECK(events.sent.empty());
}

TEST_CASE("McmStore: a minimize tells the scripts that the menu closed, and Restore that it opened")
{
    auto globals = someGlobals();
    TestEvents events;
    McmStore store;
    store.menuOpened();
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    events.sent.clear();

    // once each, as a minimized menu can be minimized again
    store.menuMinimized();
    store.menuMinimized();
    CHECK(events.sent == Events{ "OnMCMClose" });
    events.sent.clear();
    store.menuRestored();
    store.menuRestored();
    CHECK(events.sent == Events{ "OnMCMOpen" });

    // a menu that closes minimized was told closed already
    store.menuMinimized();
    events.sent.clear();
    store.close();
    store.menuClosed();
    CHECK(events.sent == Events{ "OnMCMMenuClose|MyMod" });

    // and a menu opened again is told closed as it closes
    store.menuOpened();
    events.sent.clear();
    store.menuClosed();
    CHECK(events.sent == Events{ "OnMCMClose" });
}

TEST_CASE("McmStore: a Revert after a minimize tells the scripts that the menu closed and opened, so they apply the values set back")
{
    auto globals = someGlobals();
    TestEvents events;
    McmStore store;
    store.menuOpened();
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    const auto first = globalSetting(SettingType::Switcher, 0x801);
    const auto second = globalSetting(SettingType::Switcher, 0x800);
    const Events reopened{ "OnMCMClose", "OnMCMOpen" };

    SECTION("not without a minimize, which had them apply nothing")
    {
        CHECK(store.set(first, true));
        events.sent.clear();
        store.discard();
        CHECK(events.sent.empty());
    }

    SECTION("not with no change as it minimized")
    {
        store.menuMinimized();
        store.menuRestored();
        CHECK(store.set(first, true));
        events.sent.clear();
        store.discard();
        CHECK(events.sent.empty());
    }

    SECTION("Revert of every change")
    {
        CHECK(store.set(first, true));
        store.menuMinimized();
        store.menuRestored();
        events.sent.clear();
        store.discard();
        CHECK(events.sent == reopened);

        // which the scripts applied: the next Revert has nothing of theirs to set back
        CHECK(store.set(first, true));
        events.sent.clear();
        store.discard();
        CHECK(events.sent.empty());
    }

    SECTION("Revert of one change, and of the last one")
    {
        CHECK(store.set(first, true));
        CHECK(store.set(second, false));
        store.menuMinimized();
        store.menuRestored();
        events.sent.clear();
        store.discard(first);
        CHECK(events.sent == reopened);
        events.sent.clear();
        store.discard(second);
        CHECK(events.sent == reopened);
        events.sent.clear();
        CHECK(store.set(first, true));
        store.discard(first);
        CHECK(events.sent.empty());
    }

    SECTION("not after a Save, which they applied")
    {
        CHECK(store.set(first, true));
        store.menuMinimized();
        store.menuRestored();
        CHECK(store.save().has_value());
        CHECK(store.set(first, false));
        events.sent.clear();
        store.discard();
        CHECK(events.sent.empty());
    }

    SECTION("a Revert or a Save while minimized tells them only that it closed, so it stays closed for them")
    {
        CHECK(store.set(first, true));
        store.menuMinimized();
        events.sent.clear();
        store.discard();
        CHECK(events.sent == Events{ "OnMCMClose" });

        CHECK(store.set(first, true));
        events.sent.clear();
        CHECK(store.save().has_value());
        CHECK(events.sent == Events{ "OnMCMClose" });

        // and its Restore that it opened
        events.sent.clear();
        store.menuRestored();
        CHECK(events.sent == Events{ "OnMCMOpen" });
    }
}

TEST_CASE("McmStore: a setting that is set sends MCM's event, with its mod and the id of its row")
{
    auto globals = someGlobals();
    TestEvents events;
    McmStore store;
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    events.sent.clear();

    auto withId = globalSetting(SettingType::Switcher, 0x801);
    withId.sourceId = "bOn";
    CHECK(store.set(withId, true));
    CHECK(events.sent == Events{ "OnMCMSettingChange(MyMod, bOn)", "OnMCMSettingChange|MyMod(MyMod, bOn)" });

    // a row with no id in its config, as MCM's menu sends none for it
    events.sent.clear();
    const auto noId = globalSetting(SettingType::Switcher, 0x801);
    CHECK(store.set(noId, false));
    CHECK(events.sent.empty());

    // a value that is not written, and one that is the value its global has already
    auto missing = globalSetting(SettingType::Switcher, 0x1234);
    missing.sourceId = "bMissing";
    CHECK_FALSE(store.set(missing, true));
    CHECK(store.set(withId, false));
    CHECK(events.sent.empty());
}

TEST_CASE("McmStore: a Save of a session that wrote a ModSetting tells that the pause menu opened and closed, and only that one")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\nbOn=0\n");
    auto globals = someGlobals();
    TestEvents events;
    McmStore store(mcm.path);
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    // a global, and a ModSetting MCM does not have, which is held here: no file is written
    const auto global = globalSetting(SettingType::Switcher, 0x801);
    const auto missing = modSetting(SettingType::Switcher, "bMissing:Main", Type::Bool);
    CHECK(store.set(global, true));
    CHECK(store.set(missing, true));
    events.sent.clear();
    CHECK(store.save().has_value());
    CHECK(events.sent == Events{ "OnMCMClose", "OnMCMOpen" });

    // they wait for MCM to write the player's file, which it does as Papyrus runs its call, also after the mod is left
    const auto on = modSetting(SettingType::Switcher, "bOn:Main", Type::Bool);
    CHECK(store.set(on, true));
    CHECK(store.save().has_value());
    store.frameUpdate();
    events.sent.clear();
    store.close();
    store.menuClosed();
    CHECK(events.sent == Events{ "OnMCMMenuClose|MyMod", "OnMCMClose" });
    events.sent.clear();
    mcm.write("Settings/MyMod.ini", "[Main]\nbOn=1\n");
    store.frameUpdate();
    CHECK(events.sent == Events{ "PauseMenu(opening)", "PauseMenu(closing)" });
    events.sent.clear();
    store.frameUpdate();
    CHECK(events.sent.empty());

    // nothing before a Save, and a session that ends with a change keeps it, as a Save does
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK(store.set(on, false));
    events.sent.clear();
    store.frameUpdate();
    CHECK(events.sent.empty());
    mcm.write("Settings/MyMod.ini", "[Main]\nbOn=0\n");
    store.close();
    events.sent.clear();
    store.frameUpdate();
    CHECK(events.sent == Events{ "PauseMenu(opening)", "PauseMenu(closing)" });

    // a file MCM does not write, as for a value it had already, is waited for a while
    store.open({ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    CHECK(store.set(on, true));
    CHECK(store.save().has_value());
    events.sent.clear();
    for (int frame = 1; frame < McmStore::PAUSE_MENU_WAIT_FRAMES; ++frame) {
        store.frameUpdate();
    }
    CHECK(events.sent.empty());
    store.frameUpdate();
    CHECK(events.sent == Events{ "PauseMenu(opening)", "PauseMenu(closing)" });
}

TEST_CASE("McmStore: the action of a button calls its function, and no other action is run")
{
    TestActions actions;
    TestEvents events;
    McmStore store;
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    events.sent.clear();

    const model::CallFunction call{ .plugin = PLUGIN, .formId = 0x800, .script = "MyMod:Main", .function = "Apply", .arguments = { 40, true, "a text"s } };
    CHECK(store.run(call).ran);
    const model::CallFunction global{ .plugin = {}, .formId = 0, .script = "Debug", .function = "Notification", .arguments = { "Hi"s } };
    CHECK(store.run(global).ran);
    CHECK(actions.called == std::vector{ call, global });

    // a button is no setting: MCM's menu sends no event for it
    CHECK(events.sent.empty());

    CHECK_FALSE(store.run(model::NoAction{}).ran);
    CHECK_FALSE(store.run(model::UnknownAction{ .type = "CallExternalFunction", .reason = {} }).ran);
    CHECK(actions.called.size() == 2);

    // a function of a form that is not in the game
    actions.inGame = false;
    CHECK_FALSE(store.run(call).ran);
    CHECK(actions.called.size() == 2);
}

TEST_CASE("McmStore: a setting that is set runs the action of its row, with the value in its arguments")
{
    auto globals = someGlobals();
    TestActions actions;
    McmStore store;
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });

    using Arguments = std::vector<model::Value>;
    const model::CallFunction call{ .plugin = PLUGIN,
        .formId = 0x800,
        .script = {},
        .function = "Apply",
        .arguments = { ""s, ""s, ""s, ""s, "kept"s },
        .valueArguments = { { .place = 0, .text = "{value}", .type = Type::Float },
            { .place = 1, .text = "{value}", .type = Type::Bool },
            { .place = 2, .text = "{value}", .type = Type::Int },
            { .place = 3, .text = "Is {value} of {value}", .type = Type::String } } };

    // a switcher is 1 and 0, in the type of each argument. Only the first `{value}` of a text is the value
    auto switcher = globalSetting(SettingType::Switcher, 0x801);
    switcher.action = call;
    CHECK(store.set(switcher, true));
    REQUIRE(actions.called.size() == 1);
    CHECK(actions.called[0].function == "Apply");
    CHECK(actions.called[0].arguments == Arguments{ 1.0f, true, 1, "Is 1 of {value}"s, "kept"s });
    CHECK(actions.called[0].valueArguments.empty());
    CHECK(store.set(switcher, false));
    CHECK(actions.called[1].arguments == Arguments{ 0.0f, false, 0, "Is 0 of {value}"s, "kept"s });

    // a number, which a whole number cuts at its point, and the place of a choice's option
    auto slider = globalSetting(SettingType::Slider, 0x802);
    slider.action = call;
    CHECK(store.set(slider, 1.75f));
    CHECK(actions.called[2].arguments == Arguments{ 1.75f, true, 1, "Is 1.75 of {value}"s, "kept"s });
    auto choice = globalSetting(SettingType::Dropdown, 0x803);
    choice.action = call;
    CHECK(store.set(choice, 1));
    CHECK(actions.called[3].arguments == Arguments{ 1.0f, true, 1, "Is 1 of {value}"s, "kept"s });

    // a text, which is 0 as a number, of a setting with no storage, which runs it as it is set
    auto text = settingOf(SettingType::TextInput, model::NoStorage{});
    text.action = call;
    CHECK(store.set(text, "Sanctuary"s));
    CHECK(actions.called[4].arguments == Arguments{ 0.0f, false, 0, "Is Sanctuary of {value}"s, "kept"s });

    // a global function, which has no form, the same
    auto global = globalSetting(SettingType::Switcher, 0x801);
    global.action = model::CallFunction{ .plugin = {},
        .formId = 0,
        .script = "M8rJourney",
        .function = "SetQuestRunning",
        .arguments = { ""s },
        .valueArguments = { { .place = 0, .text = "{value}", .type = Type::Bool } } };
    CHECK(store.set(global, true));
    REQUIRE(actions.called.size() == 6);
    CHECK(actions.called[5].script == "M8rJourney");
    CHECK(actions.called[5].arguments == Arguments{ true });
}

TEST_CASE("McmStore: no action is run for a value that is not set, nor one the store does not run")
{
    auto globals = someGlobals();
    TestActions actions;
    TestEvents events;
    McmStore store;
    store.open(model::Mod{ .name = "MyMod", .displayName = {}, .frontPage = {}, .pages = {} });
    events.sent.clear();

    const model::CallFunction call{ .plugin = PLUGIN, .formId = 0x800, .script = {}, .function = "Apply", .arguments = {}, .valueArguments = {} };
    auto missing = globalSetting(SettingType::Switcher, 0x1234);
    missing.action = call;
    CHECK_FALSE(store.set(missing, true));
    CHECK(actions.called.empty());

    auto other = globalSetting(SettingType::Switcher, 0x801);
    other.action = model::UnknownAction{ .type = "CallExternalFunction", .reason = {} };
    CHECK(store.set(other, true));
    CHECK(actions.called.empty());

    // a function of a form that is not in the game: the value is set, and its event is sent
    actions.inGame = false;
    auto withId = globalSetting(SettingType::Switcher, 0x803);
    withId.sourceId = "bOn";
    withId.action = call;
    CHECK(store.set(withId, true));
    CHECK(actions.called.empty());
    CHECK(common::fEqual(globals.values.at({ PLUGIN, 0x803 }), 1.0f));
    CHECK(events.sent == Events{ "OnMCMSettingChange(MyMod, bOn)", "OnMCMSettingChange|MyMod(MyMod, bOn)" });
}

namespace
{
    // a page with a color kept in four sliders of ModSettings, R, G, B and A, under a section that names it
    constexpr auto COLOR_CONFIG = R"({
        "modName": "MyMod",
        "content": [
            { "type": "section", "text": "Custom color" },
            { "type": "slider", "text": "Red", "id": "iColorR:Main", "valueOptions": { "sourceType": "ModSettingInt", "min": 0, "max": 255, "step": 5 } },
            { "type": "slider", "text": "Green", "id": "iColorG:Main", "valueOptions": { "sourceType": "ModSettingInt", "min": 0, "max": 255, "step": 5 } },
            { "type": "slider", "text": "Blue", "id": "iColorB:Main", "valueOptions": { "sourceType": "ModSettingInt", "min": 0, "max": 255, "step": 5 } },
            { "type": "slider", "text": "Alpha", "id": "iColorA:Main", "valueOptions": { "sourceType": "ModSettingInt", "min": 0, "max": 255, "step": 5 } }
        ]
    })";

    const model::Setting& colorOf(const model::Mod& mod)
    {
        return std::get<model::Setting>(std::get<model::Group>(mod.frontPage.items.front()).items.front());
    }
}

TEST_CASE("McmStore: a color kept in sliders is their r,g,b,a, and a change of it sets each slider that changes")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\r\niColorR=10\r\niColorG=20\r\niColorB=30\r\niColorA=255\r\n");
    mcm.write("Settings/MyMod.ini", "[Main]\r\niColorR=40\r\n");
    const auto mod = mcm::loadConfig(COLOR_CONFIG);
    REQUIRE(mod);
    const auto& color = colorOf(*mod);
    TestEvents events;
    McmStore store(mcm.path);
    store.open(*mod);
    events.sent.clear();

    CHECK(store.value(color).value == model::Value("40,20,30,255"s));
    CHECK(store.defaultValue(color) == model::Value("10,20,30,255"s));
    CHECK_FALSE(store.isDirty(color));

    // the alpha and the blue stay: only red and green are changes, each with its event
    CHECK(store.set(color, "100,200,30,255"s));
    CHECK(store.value(color).value == model::Value("100,200,30,255"s));
    CHECK(events.sent == Events{ "OnMCMSettingChange(MyMod, iColorR:Main)",
                             "OnMCMSettingChange|MyMod(MyMod, iColorR:Main)",
                             "OnMCMSettingChange(MyMod, iColorG:Main)",
                             "OnMCMSettingChange|MyMod(MyMod, iColorG:Main)" });
    CHECK(store.isDirty(color));
    CHECK(store.dirtyCount() == 1);
    CHECK(store.savedValue(color) == model::Value("40,20,30,255"s));

    // its Discard sets back each part
    store.discard(color);
    CHECK(store.value(color).value == model::Value("40,20,30,255"s));
    CHECK_FALSE(store.isDirty(color));
    CHECK(store.dirtyCount() == 0);

    // a text that is no color sets nothing
    CHECK_FALSE(store.set(color, "red"s));

    // after a minimize, the scripts are told once that the menu closed and opened, for all its parts set back
    CHECK(store.set(color, "100,200,30,255"s));
    store.menuMinimized();
    store.menuRestored();
    events.sent.clear();
    store.discard(color);
    CHECK(std::ranges::count(events.sent, "OnMCMClose"s) == 1);
    CHECK(events.sent.back() == "OnMCMOpen");
}

TEST_CASE("McmStore: a color kept in sliders is not available while one of them is not")
{
    const test_files::TempFolder mcm;
    mcm.write("Config/MyMod/settings.ini", "[Main]\r\niColorR=10\r\niColorG=20\r\niColorB=nothing\r\niColorA=255\r\n");
    const auto mod = mcm::loadConfig(COLOR_CONFIG);
    REQUIRE(mod);
    McmStore store(mcm.path);
    store.open(*mod);

    CHECK_FALSE(store.value(colorOf(*mod)).available);
    CHECK_FALSE(store.defaultValue(colorOf(*mod)));
}
