// Beastmaster (mods/beastmaster), run by the Lua host from a copy of the shipped folder, with fake engine events,
// components and commands (tests/lua_mod_rig.h).
#include "game_bindings.h"
#include "lua_mod_rig.h"
#include "lua_step_count.h"

#include <regex>
#include <set>
#include <sstream>

#include "loader/portraits_plan.h"

namespace {
// The animation graph the game wolf (and the scavengers' hound, and the bear pack's bear) runs: its template data on the
// server world, where render models are not (seen in game: a spawned wolf has no ModelResource there).
constexpr const char* kWolfGraph = "3180813f-a50d-47fc-be92-29a2383bd47d";

// The game stores a GUID's first three groups little-endian (see read_field in src/lua_host/fields.cpp).
std::vector<uint8_t> guid_bytes(const std::string& text) {
    auto hex = [&](size_t at) { return static_cast<uint8_t>(std::stoul(text.substr(at, 2), nullptr, 16)); };
    return {hex(6), hex(4), hex(2), hex(0), hex(11), hex(9), hex(16), hex(14),
            hex(19), hex(21), hex(24), hex(26), hex(28), hex(30), hex(32), hex(34)};
}

// Player 1 (account 0xAA, the host, level 10) at (0, 10, 0); player 2 (0xBB) at (30, 10, 0).
// `net`: a v27 core (mod messages) from the start, so Beastmaster's channel is registered.
// Natures are rolled at random: off (`natures`) unless a test turns them on.
std::map<std::string, std::string> no_natures(std::map<std::string, std::string> settings) {
    settings.emplace("natures", "false");
    settings.emplace("effects", "false");
    settings.emplace("tips", "false");
    settings.emplace("first_tame", "false");  // and the help with a first beast
    settings.emplace("welcome", "false");
    settings.emplace("notes_at", "top");  // the messages where `noted` reads them
    settings.emplace("happiness", "false");  // treats and armour the same
    settings.emplace("armour", "false");
    settings.emplace("abilities", "false");  // and the kinds' abilities
    settings.emplace("tactics", "false");    // and what beasts do together
    return settings;
}

struct BeastRig : ModRig {
    explicit BeastRig(const std::map<std::string, std::string>& settings = {}, bool net = false, bool load = true)
        : ModRig("beastmaster", L"beastmaster", no_natures(settings), [](Fake& f) {
              add_player(f, 1, 0xAA, 0, 10, 0);
              add_player(f, 2, 0xBB, 30, 10, 0);
              for (uint32_t p : {1u, 2u}) {
                  component<ecs::Level>(f, p).dataStorage[0] = 10;
                  add_entity(f, p);
                  f.attrs[{p, EMF_ATTR_MANA}] = 100;
                  f.attrs[{p, EMF_ATTR_MAX_MANA}] = 100;
              }
          }, {}, net ? std::function<void(EmfApi&)>([](EmfApi& a) { with_net(a); }) : nullptr, load) {
        with_attributes(r.api);  // a v18+ core: health, mana and damage through the game's attributes
        with_teleport(r.api);    // a v20 core
        with_windows(r.api);     // a v24 core
    }
    std::string saved() { return slurp(data); }
    // Player `p`'s camera at (x, y, z) looking along `yaw_deg` (0 = +z, 90 = +x), level.
    void look(uint32_t p, double x, double y, double z, double yaw_deg) {
        auto& in = component<ecs::PlayerInput>(r.fake, p);
        auto& cam = in.fromClient.camera;
        cam.position.x = static_cast<int64_t>(x * 4294967296.0);
        cam.position.y = static_cast<int64_t>(y * 4294967296.0);
        cam.position.z = static_cast<int64_t>(z * 4294967296.0);
        const double h = yaw_deg * 3.14159265358979 / 360.0;
        cam.orientation.x = 0;
        cam.orientation.y = static_cast<float>(std::sin(h));
        cam.orientation.z = 0;
        cam.orientation.w = static_cast<float>(std::cos(h));
    }
    // A creature running the animation graph `graph` (template data) at (x, 10, z), of `faction`, with health.
    void beast(uint32_t id, const char* graph, double x, double z, int faction, int32_t cur, int32_t max) {
        place(r.fake, id, x, 10, z);
        auto g = guid_bytes(graph);
        g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
        r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, id}] = g;
        component<ecs::Faction>(r.fake, id).faction = static_cast<emf::gen::FactionType>(faction);
        r.fake.attrs[{id, EMF_ATTR_HEALTH}] = cur;
        r.fake.attrs[{id, EMF_ATTR_MAX_HEALTH}] = max;
        add_entity(r.fake, id);
    }
    int faction(uint32_t id) { return r.fake.components[{ecs::Faction::kHash, id}][0]; }
    // StartGuardingEvents sent so far: (guarding, guarded)
    std::vector<std::pair<uint32_t, uint32_t>> guards() {
        send_events();
        std::vector<std::pair<uint32_t, uint32_t>> out;
        for (const auto& [name, b] : r.fake.emitted) {
            if (name != "StartGuardingEvent") continue;
            const auto* e = reinterpret_cast<const ecs::StartGuardingEvent*>(b.data());
            out.push_back({e->guardingEntityId.id, e->guardedEntityId.id});
        }
        return out;
    }
    // The creature the game makes for the next `n` spawns (ids 1234, 1235, ...): wild, level 1, 100 health.
    void spawnable(int n) {
        for (int i = 0; i < n; ++i) {
            const uint32_t id = r.fake.next_spawn_id + static_cast<uint32_t>(i);
            component<ecs::Faction>(r.fake, id).faction = static_cast<emf::gen::FactionType>(6);
            component<ecs::Level>(r.fake, id).dataStorage[0] = 1;
            r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 100;
            r.fake.attrs[{id, EMF_ATTR_MAX_HEALTH}] = 100;
            add_entity(r.fake, id);
        }
    }
    bool added(uint32_t entity, uint32_t attr, int32_t delta) {
        for (const auto& [e, a, d] : r.fake.attr_adds)
            if (e == entity && a == attr && d == delta) return true;
        return false;
    }
};
constexpr int kWildBeast = 6, kPlayerAlly = 11;
constexpr uint32_t kDogBait = 0x4d0a0001;
constexpr uint32_t kLeanMeat = 0x4d0a0002;  // the wolves' bait
}  // namespace

TEST_CASE("beastmaster: the roster names beasts uniquely, holds 8 per player, and comes back from the world's data") {
    BeastRig b;
    for (int i = 1; i <= 8; ++i) CHECK(b.reply("beastmaster.give wolf").find("added") != std::string::npos);
    const std::string ninth = b.reply("beastmaster.give wolf");
    CHECK(ninth.find("8") != std::string::npos);
    CHECK(ninth.find("added") == std::string::npos);
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("1. Wolf - wolf, loyalty 1, at home") != std::string::npos);
    CHECK(list.find("2. Wolf 2 - wolf") != std::string::npos);
    CHECK(list.find("8. Wolf 8 - wolf") != std::string::npos);
    b.seconds(2);
    CHECK(b.saved().find("b 0x00000000000000aa wolf ") != std::string::npos);
    // another player's collection is their own
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("no beasts") != std::string::npos);
    // the same world loads again later, with a different collection saved
    write(b.data, "b 0x00000000000000aa boar 0 0 Tusker\nb 0x00000000000000bb wolf 0 0 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    const std::string again = b.reply("beastmaster.list");
    CHECK(again.find("Tusker") != std::string::npos);
    CHECK(again.find("Wolf 2") == std::string::npos);
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("Grey") != std::string::npos);
}

TEST_CASE("beastmaster: a beast just tamed cannot fall for 5 s, then can again") {
    // a swing it began as a wild beast can land on itself once it is an ally (seen in game: a tamed minotaur's
    // three-punch combo, 2 of 3 tames, killed it just after the channel)
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    auto& h = component<ecs::Health>(b.r.fake, 50);  // the game's Health storage: [0] health, [1] its minimum
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(1);
    CHECK(h.dataStorage[1] == 20);  // the channel: it cannot go under what it has
    b.seconds(3);                   // tamed, up to 50 % (50 of 100)
    REQUIRE(b.reply("beastmaster.list").find("1. Wolf - wolf, loyalty 1, out") != std::string::npos);
    CHECK(h.dataStorage[1] == 50);  // its health cannot go under that
    h.dataStorage[1] = 0;           // (the game may write it back)
    b.seconds(2);
    CHECK(h.dataStorage[1] == 50);  // still held
    b.seconds(4);
    CHECK(h.dataStorage[1] == 0);   // 5 s after: as before
}

TEST_CASE("beastmaster: species are known by animation graph and faction") {
    BeastRig b;
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6") == "wolf");   // WildBeast
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 4") == "hound");  // Scavenger
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 3") == "unknown");
    CHECK(b.reply("beastmaster.species aed0ecec-8a98-4fd3-a450-ab4c508b0ad4 3") == "boar");  // also the Vukah's boars
    CHECK(b.reply("beastmaster.species 9c1b120e-4901-495c-9cc0-5de134fbe140 6") == "sabretooth");
    CHECK(b.reply("beastmaster.species 00000000-0000-0000-0000-000000000001 6") == "unknown");
    CHECK(b.reply("beastmaster.give dragon").find("no species dragon") != std::string::npos);
}

TEST_CASE("wilds: the wilds pack's fighting animals are beasts; a creature on a game graph at one's size is no game kind") {
    BeastRig b;
    // a fox runs the game wolf's graph at 0.65, the coloured wolves at 1.1, the panther the sabretooth's at 0.8: which
    // of them it is only replace.lua's list knows, so by graph and size they are nothing, never a wolf or a sabretooth
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 0.65") == "unknown");
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 1.1") == "unknown");
    CHECK(b.reply("beastmaster.species 9c1b120e-4901-495c-9cc0-5de134fbe140 6 0.8") == "unknown");
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6") == "wolf");        // the game's: no scale
    CHECK(b.reply("beastmaster.species 9c1b120e-4901-495c-9cc0-5de134fbe140 6 1.4") == "bear");  // the bear pack's
    CHECK(b.reply("beastmaster.species 9c1b120e-4901-495c-9cc0-5de134fbe140 6") == "sabretooth");
    CHECK(b.reply("beastmaster.give fox").find("added") != std::string::npos);
    CHECK(b.reply("beastmaster.give snow_leopard").find("added") != std::string::npos);
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("1. Fox - fox, loyalty 1, at home") != std::string::npos);
    CHECK(list.find("2. Snow leopard - snow leopard, loyalty 1, at home") != std::string::npos);
}

TEST_CASE("beastmaster: a wolf at 20 % health in front of you is tamed after a 3 s channel") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    // it calms down during the channel: an ally that comes to you (it stops fleeing, and your beasts leave it alone)
    CHECK(b.faction(50) == kPlayerAlly);
    const auto calm = b.guards();
    REQUIRE(calm.size() == 1);
    CHECK(calm[0] == std::make_pair(50u, 1u));
    CHECK(b.reply("beastmaster.list").find("no beasts") != std::string::npos);  // not yours before the channel ends
    b.seconds(4);
    CHECK(b.faction(50) == kPlayerAlly);
    for (const auto& g : b.guards()) CHECK(g == std::make_pair(50u, 1u));
    CHECK(b.added(50, EMF_ATTR_HEALTH, 30));  // up to 50 %
    CHECK(b.noted("You tamed a wolf: Wolf"));
    CHECK(b.reply("beastmaster.list").find("1. Wolf - wolf, loyalty 1, out") != std::string::npos);
}

TEST_CASE("beastmaster: a rat of houses and ruins is a beast too: known by its graph, its own bait, tamed like a wolf (GitHub #47)") {
    BeastRig b;
    const char* rat_graph = "57a2f080-1f1e-4d18-8170-2d80b756fe56";  // Enemy_Wildbeast_Rat_hook and its Coldheights kin
    CHECK(b.reply("beastmaster.list").find(", rat,") != std::string::npos);  // "no beasts yet" names it among the kinds
    CHECK(b.reply(std::string("beastmaster.species ") + rat_graph + " 6") == "rat");
    CHECK(b.r.fake.settings["beastmaster.bait_rat"] == "Food_T1_raw_fruit_Red_Berries");  // a rat takes berries
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, rat_graph, 0, 5, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    CHECK(b.noted("You tamed a rat: Rat"));
    CHECK(b.reply("beastmaster.list").find("1. Rat - rat, loyalty 1, out") != std::string::npos);
    CHECK(b.reply("beastmaster.give rat").find("added") != std::string::npos);
}

TEST_CASE("beastmaster: with nothing under the crosshair, taming takes another beast before a rat; no beast near names every kind") {
    BeastRig b;
    const std::string none = b.reply("beastmaster.tame");
    CHECK(none.find("wolf, boar, sabretooth, hound, rat, bear, aurochs or snake") != std::string::npos);
    const char* rat_graph = "57a2f080-1f1e-4d18-8170-2d80b756fe56";
    b.look(1, 0, 10.5, 0, 180);  // looking away from both: the nearest one counts
    b.beast(50, rat_graph, 0, 3, kWildBeast, 20, 100);  // rats are many in houses and ruins
    b.beast(51, kWolfGraph, 0, 6, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    CHECK(b.noted("You tamed a wolf"));
}

TEST_CASE("pack beast: the pack llama is a kind of its own: given, never wild, never tamed, not among the kinds to tame (GitHub #48)") {
    BeastRig b;
    CHECK(b.reply("beastmaster.give packllama").find("added Pack llama (pack llama)") != std::string::npos);
    CHECK(b.reply("beastmaster.spawn packllama").find("never wild") != std::string::npos);
    CHECK(b.reply("beastmaster.tame").find("wolf, boar, sabretooth, hound, rat, bear, aurochs or snake") != std::string::npos);
    // its creature (the game's cat-deer companion's graph) is never a beast to tame
    CHECK(b.reply("beastmaster.species 73702659-0000-0000-0000-000000000000 11") == "unknown");
}

TEST_CASE("pack beast: the pack llama has a slot of its own: it comes with every active slot taken, one per player, outside the collection's count") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    b.spawnable(8);
    for (int i = 0; i < 4; ++i) b.reply("beastmaster.give wolf");
    CHECK(b.reply("beastmaster.give packllama").find("added") != std::string::npos);
    CHECK(b.reply("beastmaster.give packllama").find("already") != std::string::npos);  // one per player
    // every active slot taken by wolves
    int out = 0;
    for (const char* name : {"Wolf", "Wolf 2", "Wolf 3", "Wolf 4"})
        if (b.reply(std::string("beastmaster.call ") + name).find("comes") != std::string::npos) ++out;
    REQUIRE(out >= 1);
    CHECK(b.reply("beastmaster.call Wolf 4").find("dismiss one first") != std::string::npos);
    CHECK(b.reply("beastmaster.call Pack llama").find("comes") != std::string::npos);  // its own slot
    CHECK(b.reply("beastmaster.call Wolf 4").find("dismiss one first") != std::string::npos);  // it took none of theirs
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("Pack llama - pack llama") != std::string::npos);
}

TEST_CASE("beastmaster: the channel breaks when you walk away (more than 8 m) or the beast dies") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    b.reply("beastmaster.tame");
    CHECK(b.faction(50) == kPlayerAlly);  // calm during the channel
    place(b.r.fake, 1, 0, 10, -10);  // 15 m away now
    b.seconds(4);
    CHECK(b.faction(50) == kWildBeast);  // wild again
    CHECK(b.noted("too far"));
    place(b.r.fake, 1, 0, 10, 0);
    b.reply("beastmaster.tame");
    deliver(b.r.fake, "EntityDiedEvent", died_event(50));
    b.r.fake.attrs[{50, EMF_ATTR_HEALTH}] = 0;
    b.seconds(4);
    CHECK(b.faction(50) == kWildBeast);
    CHECK(b.noted("died"));
    CHECK(b.reply("beastmaster.list").find("no beasts") != std::string::npos);
}

TEST_CASE("beastmaster: each beast's bait suits it and when you meet it: lean meat from level 1, the game's animal baits later") {
    BeastRig b;
    const std::map<std::string, std::string> want = {
        {"wolf", "Food_T1_raw_bad_meat_LeanMeat"},  // wolves are there from level 1: goats, hares and rats drop it
        {"boar", "Food_T1_raw_bad_meat_LeanMeat"},
        {"snake", "Food_T1_raw_bad_meat_LeanMeat"},
        {"hound", "Food_T2_Dog_Bait"},
        {"sabretooth", "Food_T2_Cat_Bait"},
        {"bear", "Food_T1_raw_fruit_Red_Berries"},
        {"aurochs", "Food_T1_Goat_Bait"},
        {"crimson_snake", "Food_T2_raw_bad_meat_Game"},
        {"golden_snake", "Food_T3_Turkey_Bait"},
        {"albino_snake", "Food_T5_Yak_Bait"},  // the rarest takes the hardest bait
    };
    for (const auto& [kind, item] : want) CHECK_MESSAGE(b.r.fake.settings["beastmaster.bait_" + kind] == item, kind);
}

TEST_CASE("beastmaster: a healthy beast is not tamed by defeat; with 3 baits it is tamed by feeding") {
    BeastRig b;
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 100, 100);
    CHECK(b.reply("beastmaster.tame").find("too strong") != std::string::npos);
    for (int i = 0; i < 3; ++i) {
        b.reply("beastmaster.feed");
        REQUIRE(b.r.fake.takes.size() == static_cast<size_t>(i + 1));
        const EmfItemsRequest t = b.r.fake.takes.back();
        CHECK(t.item == kLeanMeat);
        CHECK(t.count == 1u);
        CHECK(t.entity == 1u);
        t.cb(kServer, t.entity, t.item, t.count, 1, t.user);  // one bait was taken
        b.seconds(1);
    }
    CHECK(b.faction(50) == kPlayerAlly);
    CHECK(b.noted("You tamed a wolf"));
}

TEST_CASE("beastmaster: a beast that is already someone's (Faction 11) or of an unknown species is refused") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kPlayerAlly, 10, 100);
    CHECK(b.reply("beastmaster.tame").find("no beast to tame") != std::string::npos);
    b.beast(50, "00000000-0000-0000-0000-000000000099", 0, 5, kWildBeast, 10, 100);
    CHECK(b.reply("beastmaster.tame").find("no beast to tame") != std::string::npos);
    b.seconds(4);
    CHECK(b.faction(50) == kWildBeast);
}

namespace {
std::string guid_text(const uint8_t g[16]) {
    char b[40];
    std::snprintf(b, sizeof b, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", g[3], g[2], g[1],
                  g[0], g[5], g[4], g[7], g[6], g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
    return b;
}
constexpr const char* kWolfTemplate = "478381c5-585f-4264-b373-dbb1ea596eca";
bool contains(const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
}  // namespace

TEST_CASE("beastmaster: calling a wolf costs 15 % mana, spawns it beside you as your ally; a second wolf can come too") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    CHECK(b.reply("beastmaster.call 1").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kWolfTemplate);
    CHECK(std::abs(b.r.fake.spawns[0].x - 0.0) + std::abs(b.r.fake.spawns[0].z - 0.0) <= 3.0);  // beside you
    CHECK(b.added(1, EMF_ATTR_MANA, -15));
    CHECK(b.faction(1234) == kPlayerAlly);
    CHECK(b.r.fake.components[{ecs::Level::kHash, 1234}][8] == 10);  // the owner's level (dataStorage[0])
    const auto g = b.guards();
    CHECK(std::find(g.begin(), g.end(), std::make_pair(1234u, 1u)) != g.end());
    CHECK(b.reply("beastmaster.list").find("1. Wolf - wolf, loyalty 1, out") != std::string::npos);
    CHECK(b.reply("beastmaster.call Wolf").find("out already") != std::string::npos);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Wolf 2").find("comes") != std::string::npos);  // two slots: two wolves
    CHECK(b.r.fake.spawns.size() == 2);
}

TEST_CASE("beastmaster: at most 2 out; a 10 s cooldown; too little mana gives a note and nothing else") {
    BeastRig b;
    for (const char* s : {"wolf", "boar", "hound"}) b.reply(std::string("beastmaster.give ") + s);
    b.spawnable(3);
    b.reply("beastmaster.call Wolf");
    CHECK(b.reply("beastmaster.call Boar").find("wait") != std::string::npos);  // the cooldown
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Hound").find("2 beasts out") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 2);
    b.reply("beastmaster.dismiss Boar");
    CHECK(contains(b.r.fake.destroyed, 1235));
    b.r.fake.attrs[{1, EMF_ATTR_MANA}] = 5;
    CHECK(b.reply("beastmaster.call Hound").find("Not enough mana") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 2);
}

TEST_CASE("beastmaster: a beast that dies rests 60 s, its body is removed, and it can be called again after") {
    BeastRig b({{"back_after_rest", "false"}});
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    b.reply("beastmaster.call Wolf");
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));  // no loot from our own beasts
    CHECK(b.reply("beastmaster.list").find("rests 0:5") != std::string::npos);
    CHECK(b.reply("beastmaster.call Wolf").find("rests") != std::string::npos);
    b.seconds(60);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 2);
}

TEST_CASE("beastmaster: after a reload the beasts that were out come back once (no mana), in the same world only") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 1 Fang\n");
    b.spawnable(2);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kWolfTemplate);
    CHECK_FALSE(b.added(1, EMF_ATTR_MANA, -15));
    b.seconds(5);
    CHECK(b.r.fake.spawns.size() == 1);  // once
    CHECK(b.faction(1234) == kPlayerAlly);
}

// A player's report: the wolf fell and stayed home until called again; "let him come back by himself after the rest
// until dismissed".
TEST_CASE("beastmaster: a fallen beast comes back by itself after its rest, free, until dismissed; with the setting off it waits at home") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(3);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));  // its body
    CHECK(b.noted("Wolf fell; it comes back in 0:5"));
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("Wolf - wolf, loyalty 1, rests 0:5") != std::string::npos);
    CHECK(list.find("then comes back") != std::string::npos);
    CHECK(b.hud("out").find("Wolf (rests 0:5") != std::string::npos);
    CHECK(b.reply("beastmaster.call Wolf").find("comes back by itself") != std::string::npos);
    b.seconds(55);
    CHECK(b.r.fake.spawns.size() == 1);
    b.seconds(5);
    REQUIRE(b.r.fake.spawns.size() == 2);  // back beside its owner at (0, 10, 0)
    CHECK(guid_text(b.r.fake.spawns[1].guid) == kWolfTemplate);
    CHECK(std::abs(b.r.fake.spawns[1].x - 2.0) <= 1.0);
    CHECK(b.noted("Wolf is back"));
    size_t paid = 0;
    for (const auto& [e, a, d] : b.r.fake.attr_adds) paid += e == 1 && a == EMF_ATTR_MANA && d == -15;
    CHECK(paid == 1);  // free: only the call cost mana
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
    // it falls again and is sent home while it rests: it stays there
    deliver(b.r.fake, "EntityDiedEvent", died_event(1235));
    b.r.fake.attrs[{1235, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    CHECK(b.reply("beastmaster.dismiss Wolf").find("goes home") != std::string::npos);
    b.seconds(70);
    CHECK(b.r.fake.spawns.size() == 2);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, at home") != std::string::npos);
    // the setting off: a fallen beast waits at home after its rest
    b.r.fake.settings["beastmaster.back_after_rest"] = "false";
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1236));
    b.r.fake.attrs[{1236, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    CHECK(b.noted("Wolf fell; it rests for 0:5"));
    b.seconds(70);
    CHECK(b.r.fake.spawns.size() == 3);
}

// Seen live: the game's EntityDiedEvent comes a step or two after the health reads 0; a check of the beasts in between
// took the dead wolf for gone (sent home, no rest), so it did not come back after its rest.
TEST_CASE("beastmaster: a beast whose health reads 0 before the game's death event has fallen: it rests and comes back; the late event changes nothing") {
    BeastRig b({{"rest_s", "10"}});
    auto notes_with = [&](const std::string& needle) {
        size_t n = 0;
        for (const auto& x : b.r.fake.notes) n += x.find(needle) != std::string::npos;
        return n;
    };
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // dead, the event not here yet
    b.seconds(2);
    CHECK(notes_with("Wolf fell; it comes back in") == 1);
    CHECK(b.reply("beastmaster.list").find("then comes back") != std::string::npos);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));  // the game's event, late
    b.seconds(2);
    CHECK(notes_with("Wolf fell") == 1);  // once
    CHECK(contains(b.r.fake.destroyed, 1234));      // its body
    b.seconds(8);
    REQUIRE(b.r.fake.spawns.size() == 2);  // back after its 10 s rest, not later
    CHECK(b.noted("Wolf is back"));
}

TEST_CASE("beastmaster: a dead creature of another side on a beast's id is no fall (no rest, no body removed); with no rest the fall is told before the beast is back") {
    {
        BeastRig b;
        b.reply("beastmaster.give wolf");
        b.spawnable(2);
        REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
        component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(6);  // another creature's now
        b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
        b.seconds(3);
        CHECK(!b.noted("Wolf fell"));
        CHECK(!contains(b.r.fake.destroyed, 1234));  // not ours: its loot stays
        CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, at home") != std::string::npos);
    }
    {
        BeastRig b({{"rest_s", "0"}});
        b.reply("beastmaster.give wolf");
        b.spawnable(2);
        REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
        b.seconds(1);
        b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // dead, the game's event not here yet
        b.seconds(3);
        size_t fell = 0, back = 0;
        for (size_t i = 0; i < b.r.fake.notes.size(); ++i) {
            if (b.r.fake.notes[i].find("Wolf fell") != std::string::npos && !fell) fell = i + 1;
            if (b.r.fake.notes[i].find("Wolf is back") != std::string::npos && !back) back = i + 1;
        }
        REQUIRE(fell > 0);
        REQUIRE(back > 0);
        CHECK(fell < back);
    }
    {
        // a save with a beast resting and coming back: after the load its owner hears when it is back
        BeastRig c;
        write(c.data, "b 0x00000000000000aa wolf 20 1 Fang\n");
        c.spawnable(1);
        c.r.fake.session = 2;
        fire_load(1);
        c.seconds(25);
        CHECK(c.r.fake.spawns.size() == 1);
        CHECK(c.noted("Fang is back"));
    }
}

TEST_CASE("beastmaster: a resting beast that comes back holds its slot, comes back after a reload, and stays home when the setting goes off meanwhile") {
    {
        BeastRig b;
        b.reply("beastmaster.give wolf");
        b.reply("beastmaster.give boar");
        b.reply("beastmaster.give hound");
        b.spawnable(3);
        REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
        b.seconds(11);
        REQUIRE(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);  // level 10: two active slots
        deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
        b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
        b.seconds(11);
        const std::string full = b.reply("beastmaster.call Hound");
        CHECK(full.find("dismiss one first") != std::string::npos);
        CHECK(full.find("comes back by itself") != std::string::npos);  // says why the slot is taken
        CHECK(b.reply("beastmaster.dismiss Wolf").find("goes home") != std::string::npos);
        CHECK(b.reply("beastmaster.call Hound").find("comes") != std::string::npos);
    }
    {
        // a save with a beast that rests and comes back (out 1, rest 30): after a load it comes after the rest
        BeastRig c;
        write(c.data, "b 0x00000000000000aa wolf 30 1 Fang\n");
        c.spawnable(2);
        c.r.fake.session = 2;
        fire_load(1);
        c.seconds(5);
        CHECK(c.r.fake.spawns.empty());
        c.seconds(30);
        CHECK(c.r.fake.spawns.size() == 1);
    }
    {
        // the setting switched off while a beast rests: it stays home
        BeastRig d;
        d.reply("beastmaster.give wolf");
        d.spawnable(2);
        REQUIRE(d.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
        deliver(d.r.fake, "EntityDiedEvent", died_event(1234));
        d.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
        d.seconds(5);
        d.r.fake.settings["beastmaster.back_after_rest"] = "false";
        d.seconds(70);
        CHECK(d.r.fake.spawns.size() == 1);
        CHECK(d.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, at home") != std::string::npos);
    }
}

TEST_CASE("beastmaster: a remembered id that now names another entity is dropped, never written") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    REQUIRE(b.faction(1234) == kPlayerAlly);
    // the wolf is gone without a death event and its id now names a scavenger
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(4);
    b.seconds(2);
    CHECK(b.faction(1234) == 4);  // never written back to ours
    CHECK_FALSE(contains(b.r.fake.destroyed, 1234));
    CHECK(b.reply("beastmaster.list").find("1. Wolf - wolf, loyalty 1, at home") != std::string::npos);
}

TEST_CASE("beastmaster: a guest who leaves loses their beasts from the world but keeps them in the roster") {
    BeastRig b;
    write(b.data, "b 0x00000000000000bb wolf 0 1 Grey\n");
    b.spawnable(2);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 1);
    remove_entity(b.r.fake, 2);  // the guest left
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));
    CHECK(b.saved().find("b 0x00000000000000bb wolf 0 1 Grey") != std::string::npos);
    add_player(b.r.fake, 2, 0xBB, 30, 10, 0);  // back again
    add_entity(b.r.fake, 2);
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 2);
}

namespace {
size_t teleports_of(const Fake& f, uint32_t entity) {
    size_t n = 0;
    for (const auto& t : f.teleports)
        if (t.entity == entity) ++n;
    return n;
}
bool says(const std::string& reply, const std::string& part) { return reply.find(part) != std::string::npos; }
// Attack's order lives in the beast's own pick: SelectedTargets slot 0 and DynamicAggro's target switches (a fake beast
// has neither until armed()).
void armed(BeastRig& b, uint32_t id) {
    component<ecs::SelectedTargets>(b.r.fake, id);
    component<ecs::DynamicAggro>(b.r.fake, id).allowTargetSwitches = true;
}
uint32_t ordered(BeastRig& b, uint32_t id) {
    const auto& v = b.r.fake.components.at({ecs::SelectedTargets::kHash, id});
    return reinterpret_cast<const ecs::SelectedTargets*>(v.data())->targets[0].targetEntityId.id;
}
void unpick(BeastRig& b, uint32_t id) {  // the game picks something else for it
    auto& v = b.r.fake.components.at({ecs::SelectedTargets::kHash, id});
    reinterpret_cast<ecs::SelectedTargets*>(v.data())->targets[0].targetEntityId.id = 0;
}
bool held(BeastRig& b, uint32_t id) {  // its switches off: the game does not pick for it
    const auto& v = b.r.fake.components.at({ecs::DynamicAggro::kHash, id});
    return !reinterpret_cast<const ecs::DynamicAggro*>(v.data())->allowTargetSwitches;
}
// A wolf called out (entity 1234) for player 1.
void wolf_out(BeastRig& b) {
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
}
}  // namespace

TEST_CASE("beastmaster: a beast 70 m away for 3 s, or 130 m away at once, is teleported beside its owner") {
    BeastRig b;
    wolf_out(b);
    place(b.r.fake, 1234, 50, 10, 0);  // within 60 m: never
    b.seconds(4);
    CHECK(teleports_of(b.r.fake, 1234) == 0);
    place(b.r.fake, 1234, 70, 10, 0);
    b.seconds(1);
    CHECK(teleports_of(b.r.fake, 1234) == 0);  // not yet: 3 s
    b.seconds(3);
    REQUIRE(teleports_of(b.r.fake, 1234) >= 1);
    const EmfTeleport& t = b.r.fake.teleports.back();
    CHECK(std::abs(t.x - 0.0) + std::abs(t.z - 0.0) <= 3.0);  // beside its owner at (0, 10, 0)
    CHECK((t.flags & EMF_TELEPORT_FIND_GROUND) != 0);
    place(b.r.fake, 1234, 2, 10, 0);  // it arrived
    b.seconds(4);
    const size_t before = b.r.fake.teleports.size();
    place(b.r.fake, 1234, 130, 10, 0);  // far at once
    b.seconds(1);
    CHECK(b.r.fake.teleports.size() == before + 1);
}

// Seen live: "Wolf attacks (2)", but the beasts took a while: the game's AddThreatTargetEvent only raises a player's threat
// (research enemy_targets_2026-11-12), so they went only once their own senses found the creature.
TEST_CASE("beastmaster: attack writes the creature you look at as every beast's pick at once, each step for 20 s or until it dies") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(60, "00000000-0000-0000-0000-000000000099", 0, 6, 4 /* Scavenger */, 100, 100);
    CHECK(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    CHECK(ordered(b, 1234) == 60u);  // at once
    CHECK(held(b, 1234));
    unpick(b, 1234);
    b.seconds(1);
    CHECK(ordered(b, 1234) == 60u);  // written again
    b.seconds(20);
    CHECK_FALSE(held(b, 1234));      // 20 s on: the game picks again
    unpick(b, 1234);
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);

    REQUIRE(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    b.r.fake.attrs[{60, EMF_ATTR_HEALTH}] = 0;  // it died
    b.seconds(1);
    CHECK_FALSE(held(b, 1234));
}

TEST_CASE("pack beast: the pack llama never fights: Attack orders only the others, and a fight the game gives it is taken away at once") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    wolf_out(b);  // 1234
    armed(b, 1234);
    b.reply("beastmaster.give packllama");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Pack llama").find("comes") != std::string::npos);  // 1235
    armed(b, 1235);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(60, "00000000-0000-0000-0000-000000000099", 0, 6, 4 /* Scavenger */, 100, 100);
    CHECK(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    CHECK(ordered(b, 1234) == 60u);
    CHECK(ordered(b, 1235) == 0u);
    // the game's own senses pick the monster for it: the next step takes it away
    reinterpret_cast<ecs::SelectedTargets*>(b.r.fake.components.at({ecs::SelectedTargets::kHash, 1235}).data())
        ->targets[0].targetEntityId.id = 60;
    b.seconds(1);
    CHECK(ordered(b, 1235) == 0u);
}

TEST_CASE("beastmaster: attack with nothing under the crosshair goes for the nearest monster where you look, never an animal there or a monster behind") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);  // along +z
    b.beast(61, "00000000-0000-0000-0000-000000000099", 5, 20, 4 /* Scavenger */, 100, 100);  // ahead, 14 degrees aside
    b.beast(62, "00000000-0000-0000-0000-000000000099", 0, -10, 4, 100, 100);                // behind, nearer
    b.beast(63, "00000000-0000-0000-0000-000000000099", 2, 8, 5 /* Wildlife */, 100, 100);   // an animal ahead, nearer
    b.beast(64, "00000000-0000-0000-0000-000000000099", 30, 12, 4, 100, 100);                // a monster far aside
    CHECK(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    CHECK(ordered(b, 1234) == 61u);
    b.look(1, 0, 10.5, 0, 90);  // along +x: only 64 there
    CHECK(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    CHECK(ordered(b, 1234) == 64u);
    b.look(1, 0, 10.5, 0, 0);
    b.r.fake.attrs[{61, EMF_ATTR_HEALTH}] = 0;  // gone: the animal is not taken instead
    CHECK(b.reply("beastmaster.attack") == "No monster where you look (within 40 m): look at the creature to attack.");
}

// Review: an order now really forces the attack, so the crosshair must not send beasts at a player's side.
TEST_CASE("beastmaster: attack never sends beasts at a farm animal, an automated player or an ally under the crosshair") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);
    for (int faction : {12 /* FarmAnimal */, 8 /* AutomatedPlayer */, 11 /* PlayerAlly */}) {
        b.beast(65, "00000000-0000-0000-0000-000000000099", 0, 6, faction, 100, 100);
        CAPTURE(faction);
        CHECK(b.reply("beastmaster.attack").find("No monster where you look") == 0);
        CHECK(ordered(b, 1234) == 0u);
    }
}

// Review: a target that turns friendly (taming starts on it: faction 11) is no longer fought.
TEST_CASE("beastmaster: an Attack order ends when its target turns friendly") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(60, "00000000-0000-0000-0000-000000000099", 0, 6, 4 /* Scavenger */, 100, 100);
    REQUIRE(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    REQUIRE(held(b, 1234));
    component<ecs::Faction>(b.r.fake, 60).faction = static_cast<emf::gen::FactionType>(11);
    b.seconds(1);
    CHECK_FALSE(held(b, 1234));
    unpick(b, 1234);
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);
}

// Review: aggressive mode called Attack's order on the nearest foe every second, over the player's own Attack.
TEST_CASE("beastmaster: aggressive mode keeps a live Attack order (it hunts only beasts without one); a mode change ends orders") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    b.beast(70, "00000000-0000-0000-0000-000000000099", 0, 20, 4 /* Scavenger */, 100, 100);  // looked at
    b.beast(71, "00000000-0000-0000-0000-000000000099", 8, 4, 4, 100, 100);                    // nearer the owner
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    b.seconds(3);
    CHECK(ordered(b, 1234) == 70u);  // not the nearest
    b.reply("beastmaster.mode passive");
    CHECK_FALSE(held(b, 1234));      // the order ended with the mode
}

TEST_CASE("beastmaster: our beast's hit that leaves a foe at 20 % hands the killing blow to its owner, once") {
    BeastRig b;
    wolf_out(b);
    b.beast(60, "00000000-0000-0000-0000-000000000099", 0, 6, 4, 20, 100);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 60));
    deliver(b.r.fake, "HitEvent", hit_event(1234, 60));
    b.seconds(1);
    REQUIRE(b.r.fake.damages.size() == 1);
    CHECK(b.r.fake.damages[0] == std::make_tuple(1u, 60u, 20));
}

TEST_CASE("beastmaster: no credit for hits on players, allies, or foes above 25 %") {
    BeastRig b;
    wolf_out(b);
    b.beast(61, "00000000-0000-0000-0000-000000000099", 0, 6, kPlayerAlly, 10, 100);  // an ally
    b.beast(62, "00000000-0000-0000-0000-000000000099", 0, 7, 4, 50, 100);            // a foe at 50 %
    b.r.fake.attrs[{2, EMF_ATTR_HEALTH}] = 5;
    b.r.fake.attrs[{2, EMF_ATTR_MAX_HEALTH}] = 100;
    for (uint32_t target : {2u, 61u, 62u}) deliver(b.r.fake, "HitEvent", hit_event(1234, target));
    deliver(b.r.fake, "HitEvent", hit_event(99, 62));  // not our beast
    b.seconds(1);
    CHECK(b.r.fake.damages.empty());
    b.reply("beastmaster.give boar");  // the setting switches it off too
    b.r.fake.settings["beastmaster.xp_credit"] = "false";
    b.r.fake.attrs[{62, EMF_ATTR_HEALTH}] = 10;
    deliver(b.r.fake, "HitEvent", hit_event(1234, 62));
    b.seconds(1);
    CHECK(b.r.fake.damages.empty());
}

namespace {
std::map<uint32_t, bool> g_held;  // the fake keyboard for these tests: vk -> held
// Presses `vk` once on the server world (this game hosts) and lets go.
void press(BeastRig& b, uint32_t vk) {
    b.host->set_key_reader([](uint32_t k) { return g_held[k]; });
    g_held[vk] = true;
    b.host->tick(kServer);
    g_held[vk] = false;
    b.host->tick(kServer);
}
int index_of(const std::vector<std::string>& items, const std::string& start) {
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].rfind(start, 0) == 0) return static_cast<int>(i);
    return -1;
}
}  // namespace

TEST_CASE("beastmaster: the wheel lists the actions and up to 6 beasts to call; picking Call Wolf calls it") {
    BeastRig b;
    for (const char* s : {"wolf", "boar", "hound", "sabretooth", "wolf", "boar", "hound"}) b.reply(std::string("beastmaster.give ") + s);
    b.spawnable(1);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    const auto& w = b.r.fake.wheels[0];
    CHECK(w.hold == VK_F3);
    for (const char* a : {"Tame", "Feed", "Attack"}) CHECK(index_of(w.items, a) >= 0);
    CHECK(index_of(w.items, "Dismiss") < 0);  // none out: nothing to dismiss
    int calls = 0;
    for (const auto& it : w.items) calls += it.rfind("Call ", 0) == 0 && it != "Call all";
    CHECK(calls == 6);  // 7 beasts at home: 6 on the wheel
    const int wolf = index_of(w.items, "Call Wolf");
    REQUIRE(wolf >= 0);
    w.cb(kClient, wolf, w.user);  // the wheel answers on the client world
    b.seconds(1);                 // the call runs on the server's next step
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kWolfTemplate);
    CHECK(b.noted("Wolf the wolf comes"));
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
}

// ---- modes: passive, defending (the first), aggressive; one for all of a player's beasts ----
namespace {
// A creature at (x, 10, z): faction, alive (100 of 100).
void creature(BeastRig& b, uint32_t id, double x, double z, int faction) {
    place(b.r.fake, id, x, 10, z);
    component<ecs::Faction>(b.r.fake, id).faction = static_cast<emf::gen::FactionType>(faction);
    b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 100;
    b.r.fake.attrs[{id, EMF_ATTR_MAX_HEALTH}] = 100;
    add_entity(b.r.fake, id);
}
constexpr int kVukahFoe = 3, kSkeletonFoe = 10, kWildlifeAnimal = 5, kFarmAnimal = 12;
}  // namespace

TEST_CASE("beastmaster: mode is defending at first; /beastmaster mode sets passive, defending or aggressive, kept with the world") {
    BeastRig b;
    CHECK(b.reply("beastmaster.mode").find("defending") != std::string::npos);
    CHECK(b.reply("beastmaster.mode aggressive").find("aggressive") != std::string::npos);
    CHECK(b.reply("beastmaster.mode").find("aggressive") != std::string::npos);
    CHECK(b.reply("beastmaster.mode sleepy").find("passive, assist, defending or aggressive") != std::string::npos);
    CHECK(b.reply("beastmaster.mode").find("aggressive") != std::string::npos);  // unchanged
    CHECK(b.reply("beastmaster.mode Passive").find("passive") != std::string::npos);
    CHECK(b.reply("beastmaster.mode", 2, 0xBB).find("defending") != std::string::npos);  // each player their own
    b.seconds(2);
    CHECK(b.saved().find("m 0x00000000000000aa passive") != std::string::npos);
    // the same world loads again: the mode comes back with the beasts
    write(b.data, "m 0x00000000000000aa aggressive\nb 0x00000000000000aa wolf 0 0 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.mode").find("aggressive") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("Fang") != std::string::npos);
}

TEST_CASE("beastmaster: the wheel's Mode item steps defending, aggressive, passive, assist; the line at the bottom left names it") {
    BeastRig b;
    wolf_out(b);
    b.seconds(2);
    CHECK(b.hud("out").find("Beasts (defending): Wolf (out)") != std::string::npos);
    for (const char* next : {"aggressive", "passive", "assist", "defending"}) {
        CAPTURE(next);
        b.r.fake.wheels.clear();
        press(b, VK_F3);
        REQUIRE(b.r.fake.wheels.size() == 1);
        const auto w = b.r.fake.wheels[0];
        const int mode = index_of(w.items, "Mode: ");
        REQUIRE(mode >= 0);
        w.cb(kClient, mode, w.user);
        b.seconds(2);
        CHECK(b.noted(std::string("Your beasts are ") + (next == std::string("assist") ? "on assist" : next)));
        CHECK(b.hud("out").find(std::string("Beasts (") + next + "): Wolf (out)") != std::string::npos);
    }
}

TEST_CASE("beastmaster: aggressive beasts go at the nearest hostile creature within 25 m of their owner") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 20, kSkeletonFoe);    // 20 m from the owner at (0, 10, 0)
    creature(b, 71, 0, 12, kVukahFoe);       // 12 m: the nearest foe
    creature(b, 72, 3, 3, kFarmAnimal);      // a farm animal: never
    creature(b, 73, -3, 3, kWildlifeAnimal); // wildlife (a goat, a hare): never
    creature(b, 74, 4, 0, 11);               // another ally: never
    creature(b, 75, 0, 40, kSkeletonFoe);    // beyond 25 m: not yet
    armed(b, 1234);
    b.seconds(2);
    CHECK(ordered(b, 1234) == 0u);           // defending: they go only at what attacks you or them
    b.reply("beastmaster.mode aggressive");
    b.seconds(2);
    CHECK(ordered(b, 1234) == 71u);
    b.r.fake.attrs[{71, EMF_ATTR_HEALTH}] = 0;  // dead: the next nearest
    b.seconds(3);
    CHECK(ordered(b, 1234) == 70u);
    b.reply("beastmaster.mode passive");
    b.seconds(21);                           // the last order runs out
    unpick(b, 1234);
    b.seconds(3);
    CHECK(ordered(b, 1234) == 0u);           // passive: none
}

TEST_CASE("beastmaster: beasts on assist hold back until their owner hits something, then go for the last thing hit") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 20, kSkeletonFoe);
    creature(b, 71, 0, 12, kVukahFoe);
    creature(b, 72, 3, 3, kWildlifeAnimal);
    armed(b, 1234);
    b.reply("beastmaster.mode assist");
    b.seconds(2);
    CHECK(ordered(b, 1234) == 0u);  // nothing hit yet: they hold back with foes near
    deliver(b.r.fake, "HitEvent", hit_event(3, 71));  // another creature's hit is no call
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);
    deliver(b.r.fake, "HitEvent", hit_event(1, 70));
    b.seconds(1);
    CHECK(ordered(b, 1234) == 70u);
    deliver(b.r.fake, "HitEvent", hit_event(1, 72));  // the last thing hit, an animal too (a hunt together)
    b.seconds(1);
    CHECK(ordered(b, 1234) == 72u);
    b.r.fake.attrs[{72, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    unpick(b, 1234);
    b.seconds(2);
    CHECK(ordered(b, 1234) == 0u);  // it fell: they hold back again
}

TEST_CASE("beastmaster: on assist a foe just left (its bleed still ticks) does not pull the beasts back, unless the new one falls") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 20, kSkeletonFoe);
    creature(b, 71, 0, 12, kVukahFoe);
    armed(b, 1234);
    b.reply("beastmaster.mode assist");
    deliver(b.r.fake, "HitEvent", hit_event(1, 70));
    b.seconds(1);
    deliver(b.r.fake, "HitEvent", hit_event(1, 71));
    b.seconds(1);
    REQUIRE(ordered(b, 1234) == 71u);
    deliver(b.r.fake, "HitEvent", hit_event(1, 70));
    b.seconds(1);
    CHECK(ordered(b, 1234) == 71u);
    b.r.fake.attrs[{71, EMF_ATTR_HEALTH}] = 0;
    b.seconds(1);
    deliver(b.r.fake, "HitEvent", hit_event(1, 70));
    b.seconds(1);
    CHECK(ordered(b, 1234) == 70u);
}

TEST_CASE("beastmaster: only assist follows the owner's hits; hits on players, allies and oneself never send a beast") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 20, kSkeletonFoe);
    creature(b, 74, 4, 0, 11);  // an ally
    armed(b, 1234);
    b.reply("beastmaster.mode passive");
    deliver(b.r.fake, "HitEvent", hit_event(1, 70));
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);
    b.reply("beastmaster.mode assist");
    for (uint32_t target : {74u, 2u, 1u, 1234u}) deliver(b.r.fake, "HitEvent", hit_event(1, target));
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);
}

TEST_CASE("beastmaster: a beast on assist that is bitten defends itself for 10 s, then holds back again") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 12, kSkeletonFoe);
    armed(b, 1234);
    b.reply("beastmaster.mode assist");
    b.seconds(1);
    component<ecs::SelectedTargets>(b.r.fake, 1234).targets[0].targetEntityId.id = 70;  // the game's own pick
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1234));
    component<ecs::SelectedTargets>(b.r.fake, 1234).targets[0].targetEntityId.id = 70;
    b.seconds(1);
    CHECK(ordered(b, 1234) == 70u);
    b.seconds(11);
    CHECK(ordered(b, 1234) == 0u);
}

TEST_CASE("beastmaster: aggressive beasts leave bosses and players alone") {
    BeastRig b;
    wolf_out(b);
    creature(b, 80, 0, 10, kSkeletonFoe);
    component<ecs::BossHealthBar>(b.r.fake, 80);  // a boss
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    b.seconds(3);
    CHECK(ordered(b, 1234) == 0u);
}

namespace {
// What the game's AI of `id` fights: an alarmed aggro target and a chosen target, both `foe`.
void fighting(BeastRig& b, uint32_t id, uint32_t foe) {
    auto& a = component<ecs::DynamicAggro>(b.r.fake, id);
    a.targets[0].state = ecs::AggroTargetState::Alarmed;
    a.targets[0].aggro = 50.0f;
    a.targets[0].entityId.id = foe;
    component<ecs::SelectedTargets>(b.r.fake, id).targets[0].targetEntityId.id = foe;
}
// A component as it is now (component() makes a fresh one).
template <class T>
const T& now_of(BeastRig& b, uint32_t id) {
    return *reinterpret_cast<const T*>(b.r.fake.components.at({T::kHash, id}).data());
}
bool still_fighting(BeastRig& b, uint32_t id) {
    const auto& a = now_of<ecs::DynamicAggro>(b, id);
    return a.targets[0].state != ecs::AggroTargetState::Unknown || a.targets[0].aggro != 0.0f ||
           now_of<ecs::SelectedTargets>(b, id).targets[0].targetEntityId.id != 0;
}
}  // namespace

TEST_CASE("beastmaster: passive beasts' aggro and chosen targets are cleared, within a tenth of a second; defending ones are left to fight") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 10, kSkeletonFoe);
    fighting(b, 1234, 70);
    b.seconds(2);
    CHECK(still_fighting(b, 1234));  // defending: it fights
    b.reply("beastmaster.mode passive");
    b.steps(6);
    CHECK_FALSE(still_fighting(b, 1234));
    for (int phase = 0; phase < 6; ++phase) {  // the game picks it again, some time later: cleared again
        CAPTURE(phase);
        b.steps(180 + phase);
        fighting(b, 1234, 70);
        b.steps(6);
        CHECK_FALSE(still_fighting(b, 1234));
    }
}

namespace {
// The game keeps `id` peaceful toward players and their allies (its PacifiedState: the game's own Beastmaster skill
// pacifies Vukah this way until the player attacks them).
void pacify(BeastRig& b, uint32_t id, bool on) {
    auto& p = component<ecs::PacifiedState>(b.r.fake, id);
    p.canBePacified = true;
    p.isPacified = on;
    p.pacifiedBy.id = on ? 1 : 0;
}
}  // namespace

// Spirimtin (2026-11-22): with the game's Beastmaster skill the Vukah leave the player alone until attacked, but the
// beasts went for them, and then the Vukah fought back.
TEST_CASE("beastmaster (1.20): aggressive beasts and Attack's cone leave a creature the game keeps pacified; its peace over, it is a foe again") {
    BeastRig b;
    wolf_out(b);
    creature(b, 71, 5, 20, kVukahFoe);  // 21 m from the owner, 14 degrees aside of +z: in the cone, not under the crosshair
    pacify(b, 71, true);
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    b.seconds(3);
    CHECK(ordered(b, 1234) == 0u);
    b.look(1, 0, 10.5, 0, 0);  // looking along +z: not taken from the cone either
    CHECK(b.reply("beastmaster.attack") == "No monster where you look (within 40 m): look at the creature to attack.");
    pacify(b, 71, false);  // the player hit it: the game ended its peace
    b.seconds(3);
    CHECK(ordered(b, 1234) == 71u);
}

TEST_CASE("beastmaster (1.20): a beast's own fight against a pacified creature is cleared; Attack on it is the player's call") {
    BeastRig b;
    wolf_out(b);
    creature(b, 71, 0, 3, kVukahFoe);
    pacify(b, 71, true);
    creature(b, 70, 3, 0, kSkeletonFoe);
    fighting(b, 1234, 71);  // its own senses picked the pacified Vukah
    b.seconds(1);
    CHECK_FALSE(still_fighting(b, 1234));
    fighting(b, 1234, 70);  // a foe that is not pacified: left to fight
    b.seconds(1);
    CHECK(still_fighting(b, 1234));
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);  // the player aims right at the pacified Vukah and sends the beasts
    CHECK(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    fighting(b, 1234, 71);
    b.r.fake.tick += 1;  // one step, between the order's writes (once a second): its target is not cleared
    b.host->tick(kServer);
    CHECK(ordered(b, 1234) == 71u);
    CHECK(still_fighting(b, 1234));
}

// Review: a hunting order in aggressive mode is an order too; the beast's own pick of a pacified Vukah beside it must
// still be cleared, and a hunt whose target becomes pacified ends.
TEST_CASE("beastmaster (1.20): a hunting beast's own fight against a pacified creature is cleared; a hunt on one that becomes pacified ends") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 12, kSkeletonFoe);
    creature(b, 71, 3, 3, kVukahFoe);
    pacify(b, 71, true);
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    b.seconds(2);
    REQUIRE(ordered(b, 1234) == 70u);  // it hunts the skeleton
    auto& a = component<ecs::DynamicAggro>(b.r.fake, 1234);
    a.allowTargetSwitches = false;
    a.targets[1].state = ecs::AggroTargetState::Alarmed;  // its senses also took the pacified Vukah
    a.targets[1].aggro = 80.0f;
    a.targets[1].entityId.id = 71;
    b.steps(6);  // a tenth of a second (pace.lua)
    const auto& now = now_of<ecs::DynamicAggro>(b, 1234);
    CHECK(now.targets[1].aggro == 0.0f);  // cleared
    CHECK(now.targets[1].state == ecs::AggroTargetState::Unknown);
    CHECK(ordered(b, 1234) == 70u);       // the hunt goes on
    pacify(b, 70, true);                  // its quarry is pacified too: the hunt ends at the next check
    b.seconds(1);
    CHECK_FALSE(held(b, 1234));
}

TEST_CASE("beastmaster (1.20): the pacified clearing leaves a defending beast's AI state alone when it cleared nothing") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    b.seconds(1);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).state = emf::gen::enemy01::State::Combat;
    b.r.fake.tick += 1;
    b.host->tick(kServer);
    CHECK(now_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).state == emf::gen::enemy01::State::Combat);
}

TEST_CASE("beastmaster: passive beasts still go where Attack sends them, for 20 s") {
    BeastRig b;
    wolf_out(b);
    b.reply("beastmaster.mode passive");
    creature(b, 70, 0, 10, kSkeletonFoe);
    b.look(1, 0, 10.5, 0, 0);        // looking at it
    REQUIRE(b.reply("beastmaster.attack").find("attack") != std::string::npos);
    fighting(b, 1234, 70);
    b.seconds(5);
    CHECK(still_fighting(b, 1234));  // sent: left to fight
    b.seconds(16);
    CHECK_FALSE(still_fighting(b, 1234));  // 20 s on: passive again
}

// An order that ended early (its target died or turned friendly, the chase was dropped) left Attack's 20 s running: the
// passive beast fought whatever the game picked next until then.
TEST_CASE("beastmaster: a passive beast is calm again as soon as Attack's order ends early (target dead or friendly, chase dropped)") {
    for (int how = 0; how < 3; ++how) {
        CAPTURE(how);
        BeastRig b;
        wolf_out(b);
        b.reply("beastmaster.mode passive");
        creature(b, 70, 0, 10, kSkeletonFoe);
        creature(b, 71, 4, 10, kSkeletonFoe);
        b.look(1, 0, 10.5, 0, 0);  // looking at 70
        REQUIRE(b.reply("beastmaster.attack").find("attack") != std::string::npos);
        fighting(b, 1234, 70);
        b.seconds(2);
        REQUIRE(still_fighting(b, 1234));  // sent: left to fight
        if (how == 0) b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;  // it died
        if (how == 1) component<ecs::Faction>(b.r.fake, 70).faction = static_cast<emf::gen::FactionType>(kPlayerAlly);
        if (how == 2) place(b.r.fake, 1234, 0, 10, 50);  // chased beyond 45 m: it drops the chase and runs back
        b.seconds(1);                                    // the order ends at the check
        if (how == 2) {
            place(b.r.fake, 1234, 0, 10, 5);  // back beside its owner
            b.seconds(4);                     // the 3 s of coming back are over
        }
        fighting(b, 1234, 71);  // the game picks another foe for it
        b.seconds(1);
        CHECK_FALSE(still_fighting(b, 1234));  // passive again at once, not after the rest of the 20 s
    }
}

TEST_CASE("beastmaster: a beast more than 45 m from its owner drops its chase and is told to guard them again, in any mode") {
    BeastRig b;
    wolf_out(b);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 1;  // it guards its owner
    creature(b, 70, 0, 60, kSkeletonFoe);
    place(b.r.fake, 1234, 0, 10, 40);  // chasing, 40 m away: still within
    fighting(b, 1234, 70);
    b.seconds(2);
    CHECK(still_fighting(b, 1234));
    const size_t guards_before = b.guards().size();
    place(b.r.fake, 1234, 0, 10, 50);  // 50 m: beyond 45
    b.seconds(1);
    CHECK_FALSE(still_fighting(b, 1234));
    CHECK(b.guards().size() > guards_before);  // told to come back to its owner
    CHECK(teleports_of(b.r.fake, 1234) == 0);  // it runs back: within 60 m it is not teleported
}

// ---- loyalty: grows with the kills a beast takes part in; kept with the world ----
TEST_CASE("loyalty: a beast's loyalty and name are kept with the world; an older save loads at loyalty 1") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    CHECK(b.reply("beastmaster.loyalty Wolf 3").find("3") != std::string::npos);
    CHECK(b.reply("beastmaster.rename Wolf Grey Fang").find("Grey Fang") != std::string::npos);
    b.seconds(2);
    CHECK(b.saved().find("y 0x00000000000000aa 30 Grey Fang") != std::string::npos);  // 10 + 20 points
    write(b.data, "b 0x00000000000000aa wolf 0 0 Grey Fang\ny 0x00000000000000aa 30 Grey Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.list").find("1. Grey Fang - wolf, loyalty 3, at home") != std::string::npos);
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\n");  // a save from before loyalty
    b.r.fake.session = 3;
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.list").find("1. Fang - wolf, loyalty 1, at home") != std::string::npos);
}

TEST_CASE("loyalty: the admin loyalty command is for the host's console only") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    CHECK(b.reply("beastmaster.loyalty Wolf 11").find("1-10") != std::string::npos);
    CHECK(b.reply("beastmaster.loyalty Wolf 5", 1, 0xAA).find("console") != std::string::npos);  // from the chat
    CHECK(b.reply("beastmaster.list").find("loyalty 1,") != std::string::npos);
}

TEST_CASE("loyalty: rename takes 1-20 characters and no name the collection has") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");  // Wolf, Wolf 2
    CHECK(b.reply("beastmaster.rename 1 Rex").find("Rex") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("1. Rex - wolf") != std::string::npos);
    CHECK(b.reply("beastmaster.rename Rex wolf 2").find("taken") != std::string::npos);
    CHECK(b.reply("beastmaster.rename 2").find("1-20") != std::string::npos);
    CHECK(b.reply("beastmaster.rename 2 " + std::string(21, 'a')).find("1-20") != std::string::npos);
    CHECK(b.reply("beastmaster.rename 9 Max").find("No such beast") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("2. Wolf 2 - wolf") != std::string::npos);
}

namespace {
// A component as it is now, to change (component() makes a fresh one).
template <class T>
T& live_of(BeastRig& b, uint32_t id) {
    return *reinterpret_cast<T*>(b.r.fake.components.at({T::kHash, id}).data());
}
constexpr int64_t kSpawnNs = 7000000000000LL;  // the game's time (ns) at a called beast's spawn: its SpawnTime
// The creature the next call spawns (id): its template's damage multiplier 1, its base health 100, its SpawnTime
// kSpawnNs, optionally a scale.
void next_beast(BeastRig& b, uint32_t id, float scale = 0.0f) {
    b.spawnable(1);
    component<ecs::DamageMod>(b.r.fake, id).dataStorage[2] = 1.0f;
    component<ecs::Health>(b.r.fake, id).dataStorage[2] = 100;
    component<ecs::SpawnTime>(b.r.fake, id).spawnTime.value = kSpawnNs;
    if (scale > 0.0f) component<ecs::ScaleComponent>(b.r.fake, id).uniformScale = scale;
}
}  // namespace

// The owner (2026-11-23), after Spirimtin's "wolves are weak at my level": a bit stronger, and a setting for it. Seen
// live: a wolf with 70 health fell to two hits of a Vukah warrior (48 each), staggered by each.
TEST_CASE("beastmaster (1.20): beasts are a bit stronger by default (health 150 %, damage 125 % of their role); the settings change it live") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 80);  // the adder: 100 x 1.2 x 1.5 - 100
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * 1.25));
    b.r.fake.settings["beastmaster.beast_health"] = "200";
    b.r.fake.settings["beastmaster.beast_damage"] = "100";
    for (auto& [mod, cb] : b.r.fake.setting_watchers)  // the Mods tab changed them
        if (mod == "beastmaster") {
            cb.first(kServer, "beastmaster", "beast_health", cb.second);
            cb.first(kServer, "beastmaster", "beast_damage", cb.second);
        }
    b.seconds(1);
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 140);  // 100 x 1.2 x 2 - 100, on the beast out at once
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
}

TEST_CASE("loyalty: a called wolf has its role, 1.2x health and 1.15x damage; at loyalty 10 1.44x and 1.38x") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 20);  // the adder: 100 x 0.2
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
    b.reply("beastmaster.dismiss all");
    b.reply("beastmaster.loyalty Wolf 10");
    next_beast(b, 1235);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::Health>(b, 1235).dataStorage[3] == 44);  // 100 x 1.2 x 1.2 - 100
    CHECK(now_of<ecs::DamageMod>(b, 1235).dataStorage[2] == doctest::Approx(1.38));
}

TEST_CASE("loyalty: the health of a beast sent home or fallen is not kept up on the creature that gets its id") {
    for (const bool falls : {false, true}) {
        for (int phase = 0; phase < 6; ++phase) {
            CAPTURE(falls);
            CAPTURE(phase);
            BeastRig b;
            wolf_out(b);
            component<ecs::Health>(b.r.fake, 1234).dataStorage[3 - 1] = 100;
            b.steps(60 + phase);
            REQUIRE(now_of<ecs::Health>(b, 1234).dataStorage[3] != 0);
            if (falls) {
                deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
            } else {
                b.reply("beastmaster.dismiss Wolf");
            }
            component<ecs::Health>(b.r.fake, 1234).dataStorage[3 - 1] = 100;  // another creature's, at once on that id
            component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kWildBeast);
            b.steps(30);
            CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 0);
        }
    }
}

TEST_CASE("loyalty: a tamed bear's health is its role (2.2x), not the wild bear's 2.5x") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    b.reply("beastmaster.give bear");
    next_beast(b, 1234, 1.4f);
    REQUIRE(b.reply("beastmaster.call Bear").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 120);
    CHECK(now_of<ecs::ScaleComponent>(b, 1234).uniformScale == doctest::Approx(1.4));  // loyalty 1: its own size
}

namespace {
// The size a spawn was given (spawn_ex's ScaleComponent), or -1 when none.
float scale_given(const Fake::Spawn& sp) {
    for (const auto& [hash, data] : sp.extra)
        if (hash == ecs::ScaleComponent::kHash && data.size() >= sizeof(ecs::ScaleComponent))
            return reinterpret_cast<const ecs::ScaleComponent*>(data.data())->uniformScale;
    return -1.0f;
}
}  // namespace

TEST_CASE("loyalty: a beast is called at its loyalty's size (a bear 1.4 x 1.25 at 10, a game wolf 1.25); at loyalty 1 its own") {
    // the game draws a creature at the size it is made with: a ScaleComponent changed later is not drawn
    BeastRig b;
    b.reply("beastmaster.give bear");
    b.reply("beastmaster.loyalty Bear 10");
    next_beast(b, 1234, 1.4f);
    REQUIRE(b.reply("beastmaster.call Bear").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(scale_given(b.r.fake.spawns[0]) == doctest::Approx(1.75));
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.loyalty Wolf 10");
    next_beast(b, 1235);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(scale_given(b.r.fake.spawns[1]) == doctest::Approx(1.25));  // the game's wolf grows too
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.dismiss all");  // two out: the most
    next_beast(b, 1236);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 3);
    CHECK(scale_given(b.r.fake.spawns[2]) == -1.0f);  // loyalty 1: as its template makes it
}

TEST_CASE("loyalty: a beast out follows its owner's level, also when the owner levels up") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    CHECK(now_of<ecs::Level>(b, 1234).dataStorage[0] == 10);  // its owner's
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).nextUpdateTime.value = 999;
    live_of<ecs::Level>(b, 1).dataStorage[0] = 11;  // the owner levels up
    b.seconds(2);
    CHECK(now_of<ecs::Level>(b, 1234).dataStorage[0] == 11);
    CHECK(now_of<ecs::DynamicEnemyScaling>(b, 1234).nextUpdateTime.value == 0);  // the game rescales it
}

namespace {
bool healed(BeastRig& b, uint32_t id) {
    for (const auto& [e, a, d] : b.r.fake.attr_adds)
        if (e == id && a == EMF_ATTR_HEALTH && d > 0) return true;
    return false;
}
}  // namespace

TEST_CASE("loyalty: a beast heals 5 % of its maximum health a second, 5 s after its last hit") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(6);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 40;  // 40 of 100, hurt in a fight
    deliver(b.r.fake, "HitEvent", hit_event(60, 1234));
    b.r.fake.attr_adds.clear();
    b.seconds(3);
    CHECK_FALSE(healed(b, 1234));                 // 3 s after its last hit: not yet
    b.seconds(3);
    CHECK(b.added(1234, EMF_ATTR_HEALTH, 5));     // 5 % of 100
    b.r.fake.attr_adds.clear();
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    b.seconds(2);
    CHECK_FALSE(healed(b, 1234));                 // full: nothing more
}

TEST_CASE("loyalty: a hostile foe the beast hit in the last 30 s dies: a point; wildlife, farm animals and old hits give none") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    next_beast(b, 1235);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    creature(b, 70, 0, 10, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 70));
    deliver(b.r.fake, "HitEvent", hit_event(1235, 70));
    deliver(b.r.fake, "EntityDiedEvent", died_event(70));
    b.seconds(1);
    CHECK(b.saved().find("y 0x00000000000000aa 1 Wolf") != std::string::npos);  // both took part: a point each
    CHECK(b.saved().find("y 0x00000000000000aa 1 Boar") != std::string::npos);
    creature(b, 72, 3, 3, kFarmAnimal);  // a farm animal: no point
    deliver(b.r.fake, "HitEvent", hit_event(1234, 72));
    deliver(b.r.fake, "EntityDiedEvent", died_event(72));
    creature(b, 71, 0, 12, kSkeletonFoe);  // hit 31 s before it dies: no point
    deliver(b.r.fake, "HitEvent", hit_event(1234, 71));
    b.seconds(31);
    deliver(b.r.fake, "EntityDiedEvent", died_event(71));
    creature(b, 73, 0, 14, kSkeletonFoe);  // it only hit the wolf: no point
    deliver(b.r.fake, "HitEvent", hit_event(73, 1234));
    deliver(b.r.fake, "EntityDiedEvent", died_event(73));
    b.seconds(1);
    CHECK(b.saved().find("y 0x00000000000000aa 1 Wolf") != std::string::npos);
}

TEST_CASE("loyalty: the tenth point brings loyalty 2: the owner hears it, the beast is stronger at once and stays so") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}, {"rest_s", "5"}});
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    for (uint32_t i = 0; i < 10; ++i) {
        if (i == 9) CHECK(b.reply("beastmaster.list").find("loyalty 1,") != std::string::npos);
        creature(b, 100 + i, 0, 10, kSkeletonFoe);
        deliver(b.r.fake, "HitEvent", hit_event(1234, 100 + i));
        deliver(b.r.fake, "EntityDiedEvent", died_event(100 + i));
        b.seconds(1);
    }
    CHECK(b.noted("Wolf reached loyalty 2: a talent point to spend at a stable."));
    CHECK(b.reply("beastmaster.list").find("loyalty 2,") != std::string::npos);
    const double damage = 1.15 * (1 + 0.2 / 9);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(damage));
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));  // it falls
    next_beast(b, 1235);
    b.seconds(12);
    REQUIRE(b.noted("Wolf is back"));  // by itself after its rest
    b.seconds(1);
    CHECK(b.reply("beastmaster.list").find("loyalty 2,") != std::string::npos);
    CHECK(now_of<ecs::DamageMod>(b, 1235).dataStorage[2] == doctest::Approx(damage));
}

TEST_CASE("loyalty: a beast that falls rests 60 s, so it is back for the next fight but not in this one") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    CHECK(b.reply("beastmaster.list").find("rests 1:00") != std::string::npos);
    CHECK(b.r.fake.settings["beastmaster.loyalty_pace"] == "1");
}

TEST_CASE("loyalty: a name that is a number or 'all' is refused (beasts are called and sent home by number, and all)") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    for (const char* name : {"2", "007", "1e0", "all", "ALL"}) {
        CAPTURE(name);
        CHECK(b.reply(std::string("beastmaster.rename Wolf ") + name).find("number") != std::string::npos);
    }
    CHECK(b.reply("beastmaster.list").find("1. Wolf - wolf") != std::string::npos);
}

TEST_CASE("loyalty: a y line belongs to the beast of that name, also a name that looks like a number (an older save)") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 2\nb 0x00000000000000aa boar 0 0 Fang\ny 0x00000000000000aa 30 2\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("1. 2 - wolf, loyalty 3") != std::string::npos);
    CHECK(list.find("2. Fang - boar, loyalty 1") != std::string::npos);
}

TEST_CASE("loyalty: a beast on an entity id the game gave out before gets its own template's damage, not the old beast's") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    b.reply("beastmaster.give bear");
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234, 1.4f);
    component<ecs::DamageMod>(b.r.fake, 1234).dataStorage[2] = 1.5f;  // the pack bear's template
    REQUIRE(b.reply("beastmaster.call Bear").find("comes") != std::string::npos);
    b.seconds(1);
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(6);  // the id names another creature now
    b.seconds(2);
    b.r.fake.next_spawn_id = 1234;  // the game gives the id out again: to the wolf
    next_beast(b, 1234);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
}

TEST_CASE("loyalty: a beast the game will neither bring back nor call again leaves the mod running") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.r.fake.teleport_ok = false;
    b.r.fake.spawn_fails = true;
    place(b.r.fake, 1234, 130, 10, 0);  // far: it is brought back, and both ways fail
    b.seconds(3);
    CHECK(b.reply("beastmaster.mode").find("defending") != std::string::npos);  // the mod still answers
}

TEST_CASE("loyalty: when the game sets a beast's damage multiplier again (a rescale), its role and loyalty go on top") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    REQUIRE(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
    live_of<ecs::DamageMod>(b, 1234).dataStorage[2] = 2.0f;  // the game's rescale (a world's enemy damage factor)
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).lastDamageMultiplier = 2.0f;
    b.seconds(2);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.3));
    b.seconds(2);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.3));  // not again on top of itself
}

// ---- the stable: active slots, the Beasts window ----
TEST_CASE("stable: active flags and the stabled flag are kept with the world; an older save loads with none active, not stabled") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "a 0x00000000000000aa Tusk\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.reply("beastmaster.mode passive");  // a change: the world's data is written
    b.seconds(1);
    CHECK(b.saved().find("a 0x00000000000000aa Tusk") != std::string::npos);
    CHECK(b.saved().find("a 0x00000000000000aa Fang") == std::string::npos);
    CHECK(b.saved().find("s 1") != std::string::npos);
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\n");  // a 1.5.0 save
    b.r.fake.session = 3;
    fire_load(1);
    b.seconds(1);
    b.reply("beastmaster.mode aggressive");
    b.seconds(1);
    CHECK(b.saved().find("\na ") == std::string::npos);
    CHECK(b.saved().find("s 1") == std::string::npos);
}

TEST_CASE("stable: one active slot at the start, more at levels 10, 20 and 30; a level of 0 turns a slot off") {
    BeastRig b;
    component<ecs::Level>(b.r.fake, 1).dataStorage[0] = 5;
    CHECK(b.reply("beastmaster.slots").find("Active slots: 1 (slot 2 at level 10)") != std::string::npos);
    component<ecs::Level>(b.r.fake, 1).dataStorage[0] = 25;
    CHECK(b.reply("beastmaster.slots").find("Active slots: 3 (slot 4 at level 30)") != std::string::npos);
    component<ecs::Level>(b.r.fake, 1).dataStorage[0] = 30;
    CHECK(b.reply("beastmaster.slots").find("Active slots: 4") != std::string::npos);
    BeastRig off({{"slot3_level", "0"}});
    component<ecs::Level>(off.r.fake, 1).dataStorage[0] = 25;
    CHECK(off.reply("beastmaster.slots").find("Active slots: 2 (slot 4 at level 30)") != std::string::npos);
}


// The render model of the game's animal bed (animalprops_farm_animal_sleep_01, the item
// Animal_Farm_Housing_Sleeping_Bed): a stable (mods/beastmaster/stable.lua MODELS).
constexpr const char* kStableModel = "daeb81bb-8398-4128-9107-c75b2e3e7d5b";
// The large animal bed (animalprops_farm_animal_sleep_large_01, Animal_Farm_Housing_Sleeping_Bed_YAK_Sanddigger).
constexpr const char* kLargeStableModel = "7dd9139a-fba7-4e60-8b5a-fa853c250ef7";
constexpr const char* kDenModel = "d63cd8a8-cb0f-46f2-a0af-2fe66ecac1f7";
// A flame altar (the heart of a base) at (x, 10, z).
void flame_altar(BeastRig& b, uint32_t id, double x, double z) {
    place(b.r.fake, id, x, 10, z);
    component<ecs::BaseIdComponent>(b.r.fake, id);
    add_entity(b.r.fake, id);
}
// A placed prop with a render model (the stable's by default; none: nullptr) at (x, y, z).
void stable_prop(BeastRig& b, uint32_t id, double x, double y, double z, const char* model = kStableModel) {
    place(b.r.fake, id, x, y, z);
    if (model) b.r.fake.templates[{ecs::ModelResource::kHash, id}] = guid_bytes(model);
    component<ecs::StaticCollider>(b.r.fake, id);
    add_entity(b.r.fake, id);
}

TEST_CASE("stable: a built prop with the stable's model in a base is a stable; another prop, or one outside every base, is not") {
    BeastRig b;
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);
    stable_prop(b, 951, 8, 10, 0, "2ff37fdb-4bf7-4074-a8c9-b75f47511d24");  // another prop in the base: a dog bed
    stable_prop(b, 952, 300, 10, 0);                                         // a village's, far from every base
    CHECK(b.reply("beastmaster.stable list") == "No stable in this world yet: build an animal bed (the straw bed for farm "
                                                     "animals) in your base, or mark a prop with beastmaster.stable mark.");
    b.seconds(32);  // the next search of the world (one every 30 s)
    const std::string list = b.reply("beastmaster.stable list");
    CHECK(list.find("1. Animal bed at 5, 10, 0 (5 m from you)") != std::string::npos);
    CHECK(list.find("300") == std::string::npos);
    CHECK(list.find("2. ") == std::string::npos);
    stable_prop(b, 953, -6, 10, 0, kLargeStableModel);
    b.seconds(32);
    CHECK(b.reply("beastmaster.stable list").find("2. Large animal bed at -6, 10, 0") != std::string::npos);
}

TEST_CASE("stable: in a big world every search finds the old stables, the new ones and which are gone") {
    BeastRig b;
    with_offers(b.r.api);
    for (uint32_t i = 0; i < 9000; ++i) b.r.fake.entities.push_back(100000 + i);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);
    stable_prop(b, 951, 0, 10, 2, nullptr);
    CHECK(b.reply("beastmaster.stable mark").rfind("Marked", 0) == 0);  // 951: known by its place alone
    auto list = [&] { return b.reply("beastmaster.stable list"); };
    auto prompted = [&](uint32_t id) {
        return std::any_of(b.r.fake.offers.begin(), b.r.fake.offers.end(), [&](const auto& o) { return o.entity == id; });
    };
    b.steps(35 * 60);
    CHECK(says(list(), "Animal bed at 5, 10, 0"));
    for (int round = 0; round < 5; ++round) {
        CAPTURE(round);
        b.r.fake.offers.clear();
        b.steps(34 * 60);
        CHECK(says(list(), "Animal bed at 5, 10, 0"));
        CHECK(says(list(), "marked prop at 0, 10, 2"));
        CHECK(prompted(950));
        CHECK(prompted(951));
    }
    stable_prop(b, 953, -6, 10, 0, kLargeStableModel);
    flame_altar(b, 901, 300, 0);
    stable_prop(b, 954, 305, 10, 0);
    remove_entity(b.r.fake, 950);
    b.steps(34 * 60);
    CHECK(says(list(), "Large animal bed at -6, 10, 0"));
    CHECK(says(list(), "Animal bed at 305, 10, 0"));
    CHECK_FALSE(says(list(), "at 5, 10, 0"));
    b.steps(34 * 60);
    CHECK(says(list(), "Animal bed at 305, 10, 0"));
    remove_entity(b.r.fake, 901);  // its base is gone
    b.steps(34 * 60);
    CHECK_FALSE(says(list(), "at 305, 10, 0"));
}

namespace {
// 9000 props, their ids 100000 on.
void props(BeastRig& b) {
    for (uint32_t i = 0; i < 9000; ++i) b.r.fake.entities.push_back(100000 + i);
}
}  // namespace

// The game gives ids out again: a base that streams out and in (or an altar put up anew) can come back on ids that were
// props until then, without the id ever leaving the world's list.
TEST_CASE("stable: in a big world a stable, its altar or a Breeding Den that comes back on the id of a known prop stays known") {
    for (const char* what : {"stable", "altar", "den"}) {
        for (uint32_t id = 100005; id < 100009; ++id) {
            CAPTURE(what);
            CAPTURE(id);
            BeastRig b({{"breeding", "true"}});
            props(b);
            flame_altar(b, 900, 0, 0);
            stable_prop(b, 950, 5, 10, 0);
            stable_prop(b, 960, 0, 10, 6, kDenModel);
            b.steps(100 * 60);
            REQUIRE(says(b.reply("beastmaster.stable list"), "Animal bed at 5, 10, 0"));
            REQUIRE(says(b.saved(), "d 0.0 10.0 6.0"));
            if (what[0] == 's') {
                remove_entity(b.r.fake, 950);
                stable_prop(b, id, 5, 10, 0);
            } else if (what[0] == 'a') {
                remove_entity(b.r.fake, 900);
                flame_altar(b, id, 0, 0);
            } else {
                remove_entity(b.r.fake, 960);
                stable_prop(b, id, 0, 10, 6, kDenModel);
            }
            int missed = 0;
            for (int i = 0; i < 130; ++i) {
                b.steps(60);
                missed += !says(b.reply("beastmaster.stable list"), "Animal bed at 5, 10, 0");
                missed += !says(b.saved(), "d 0.0 10.0 6.0");
            }
            CHECK(missed == 0);
        }
    }
}

TEST_CASE("stable: in a big world a Breeding Den that was out of the world for a while beside its player is not forgotten") {
    for (uint32_t id = 100005; id < 100009; ++id) {
        for (int away : {5, 20, 35, 50}) {
            CAPTURE(id);
            CAPTURE(away);
            BeastRig b({{"breeding", "true"}});
            props(b);
            flame_altar(b, 900, 0, 0);
            stable_prop(b, 960, 0, 10, 6, kDenModel);
            b.steps(100 * 60);
            REQUIRE(says(b.saved(), "d 0.0 10.0 6.0"));
            remove_entity(b.r.fake, 960);
            b.steps(away * 60);
            stable_prop(b, id, 0, 10, 6, kDenModel);
            for (int i = 0; i < 130; ++i) {
                b.steps(60);
                CHECK(says(b.saved(), "d 0.0 10.0 6.0"));
            }
        }
    }
}

TEST_CASE("stable: in a big world a Breeding Den taken down is forgotten, a while later") {
    BeastRig b({{"breeding", "true"}});
    props(b);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 960, 0, 10, 6, kDenModel);
    b.steps(100 * 60);
    REQUIRE(says(b.saved(), "d 0.0 10.0 6.0"));
    remove_entity(b.r.fake, 960);
    b.steps(100 * 60);
    CHECK_FALSE(says(b.saved(), "d 0.0 10.0 6.0"));
}

TEST_CASE("stable: at 10 steps a second a search of a big world takes no longer than 8 s") {
    BeastRig b;
    for (uint32_t i = 0; i < 40000; ++i) b.r.fake.entities.push_back(100000 + i);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);  // the last of the list
    b.steps(300, 6);                 // the first search was over before all this came; 30 s later is the next
    REQUIRE_FALSE(says(b.reply("beastmaster.stable list"), "Animal bed at 5, 10, 0"));
    b.steps(80, 6);
    CHECK(says(b.reply("beastmaster.stable list"), "Animal bed at 5, 10, 0"));
}

TEST_CASE("stable: in a big world a stable built on the id of a known prop is found within 70 s") {
    for (uint32_t id = 100005; id < 100009; ++id) {
        CAPTURE(id);
        BeastRig b;
        props(b);
        flame_altar(b, 900, 0, 0);
        b.steps(100 * 60);
        int longest = 0;
        for (int phase = 0; phase < 4; ++phase) {
            stable_prop(b, id, 5, 10, 0);
            int s = 0;
            while (!says(b.reply("beastmaster.stable list"), "Animal bed at 5, 10, 0") && s < 200) b.steps(60), ++s;
            if (s > longest) longest = s;
            b.r.fake.templates.erase({ecs::ModelResource::kHash, id});  // taken down, the id a prop's again
            b.steps((80 + 9 * phase) * 60);
            REQUIRE_FALSE(says(b.reply("beastmaster.stable list"), "Animal bed at 5, 10, 0"));
        }
        CHECK(longest <= 70);
    }
}

TEST_CASE("stable: on the host, a stable whose model only the client world has is found") {
    BeastRig b;
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 10, 10, 0);
    // render models are client-side: the model is there while the host's client world steps, not on the server's
    const auto model = b.r.fake.templates[{ecs::ModelResource::kHash, 950}];
    for (int i = 0; i < 4; ++i) {
        b.r.fake.templates[{ecs::ModelResource::kHash, 950}] = model;
        b.host->tick(kClient);
        b.r.fake.templates.erase({ecs::ModelResource::kHash, 950});
        b.seconds(1);
    }
    CHECK(b.reply("beastmaster.stable list").find("1. Animal bed at 10, 10, 0") != std::string::npos);
}

TEST_CASE("stable: on the host, a bed built while the world runs counts within 10 s; one taken down stops counting as fast") {
    BeastRig b;
    flame_altar(b, 900, 0, 0);
    // render models are client-side: the model is on the client world only, which steps with the server's
    const auto model = guid_bytes(kStableModel);
    auto step_both = [&](int secs) {
        for (int i = 0; i < secs * 60; ++i) {
            b.r.fake.templates[{ecs::ModelResource::kHash, 950}] = model;
            b.host->tick(kClient);
            b.r.fake.templates.erase({ecs::ModelResource::kHash, 950});
            b.r.fake.tick += 1;
            b.host->tick(kServer);
        }
    };
    step_both(35);  // the first searches of both worlds are done
    stable_prop(b, 950, 10, 10, 0, nullptr);
    step_both(10);
    CHECK(b.reply("beastmaster.stable list").find("1. Animal bed at 10, 10, 0") != std::string::npos);
    remove_entity(b.r.fake, 950);  // taken down
    step_both(10);
    CHECK(b.reply("beastmaster.stable list").rfind("No stable in this world yet: build an animal bed", 0) == 0);
}

TEST_CASE("stable: the host marks a prop as a stable, it is kept with the world and found again by place after a reload") {
    BeastRig b;
    stable_prop(b, 960, 0, 10, 5, nullptr);  // any prop (a post, a trough): its model unknown here
    b.look(1, 0, 11.5, 0, 0);                // looking along +z at it
    CHECK(b.reply("beastmaster.stable mark") == "Marked: this prop is a stable now (at 0, 10, 5).");
    b.seconds(1);
    CHECK(b.saved().find("k 0.00 10.00 5.00 -") != std::string::npos);
    CHECK(b.reply("beastmaster.stable list").find("1. marked prop at 0, 10, 5 (5 m from you)") != std::string::npos);
    b.r.fake.session = 2;  // a reload: the mark comes back with the world's data, by its place
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.stable list").find("1. marked prop at 0, 10, 5") != std::string::npos);
    CHECK(b.reply("beastmaster.stable mark") == "That is a stable already.");
    b.look(1, 0, 11.5, 0, 180);  // looking away
    CHECK(b.reply("beastmaster.stable mark").rfind("Look at a prop", 0) == 0);
    for (const auto& c : b.r.fake.commands)  // the host's and admins' command, not every player's
        if (c.name == "beastmaster.stable") CHECK(c.flags == 0u);
}

TEST_CASE("stable: unmark takes the mark off; without camera data mark takes the prop nearest the sender within 3 m") {
    BeastRig b;
    stable_prop(b, 960, 0, 10, 2, nullptr);  // 2 m from the host, whose camera the server does not know
    CHECK(b.reply("beastmaster.stable mark") == "Marked: the prop nearest to you (at 0, 10, 2) is a stable now.");
    CHECK(b.reply("beastmaster.stable unmark") == "Unmarked: the prop at 0, 10, 2 is no stable now.");
    CHECK(b.reply("beastmaster.stable list").rfind("No stable in this world now (there was one: only active beasts can be "
                                                      "called): build an animal bed", 0) == 0);
    b.seconds(1);
    CHECK(b.saved().find("k 0.00") == std::string::npos);
    CHECK(b.reply("beastmaster.stable unmark") == "No marked stable within 8 m.");
    place(b.r.fake, 960, 0, 10, 6);  // too far for a mark without camera data
    CHECK(b.reply("beastmaster.stable mark").rfind("Look at a prop", 0) == 0);
}

namespace {
constexpr uint32_t kE = 0x45;  // the stable_key default
// A prop 3 m in front of player 1, marked as a stable, with player 1 looking at it.
void at_stable(BeastRig& b) {
    stable_prop(b, 960, 0, 10, 3, nullptr);
    b.look(1, 0, 11.5, 0, 0);
    REQUIRE(b.reply("beastmaster.stable mark").rfind("Marked: ", 0) == 0);
}
// The Beasts window as last drawn: the last update, else the window opened.
const Fake::Win& shown(BeastRig& b) {
    return b.r.fake.window_updates.empty() ? b.r.fake.windows.back() : b.r.fake.window_updates.back();
}
int row_at(const Fake::Win& w, const std::string& key) {
    for (size_t i = 0; i < w.keys.size(); ++i)
        if (w.keys[i] == key) return static_cast<int>(i);
    return -1;
}
std::string text_at(const Fake::Win& w, const std::string& key) {
    const int i = row_at(w, key);
    return i < 0 ? "<none>" : w.texts[static_cast<size_t>(i)];
}
uint32_t flags_at(const Fake::Win& w, const std::string& key) {
    const int i = row_at(w, key);
    return i < 0 ? 0xFFFFFFFFu : w.widgets[static_cast<size_t>(i)].flags;
}
bool shows(const Fake::Win& w, const std::string& part) {
    for (const auto& t : w.texts)
        if (t.find(part) != std::string::npos) return true;
    return false;
}
// A click on the open window's row or button `key` (the core's event, on the server world).
void click(BeastRig& b, const std::string& key, uint32_t kind = EMF_UI_CLICK) {
    REQUIRE(!b.r.fake.windows.empty());
    const Fake::Win w = b.r.fake.windows.back();
    EmfUiEvent e{};
    e.size = sizeof e;
    e.kind = kind;
    e.window = w.id.c_str();
    e.key = key.c_str();
    e.from_key = "";
    e.reason = EMF_UI_BY_PLAYER;
    w.cb(kServer, &e, w.user);
}
// Player 1's beasts from a save: Fang (wolf, active), Tusk (boar), Rex (hound); the world has had a stable.
void three_beasts(BeastRig& b) {
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "b 0x00000000000000aa hound 0 0 Rex\na 0x00000000000000aa Fang\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
}
}  // namespace

TEST_CASE("stable: E at a stable opens the Beasts window with the slots and the stable list") {
    BeastRig b;  // level 10: two slots, slot 3 at level 20, slot 4 at level 30
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    const Fake::Win& w = b.r.fake.windows.back();
    CHECK(w.id == "beastmaster.stable");
    CHECK(w.title == "Beasts");
    CHECK(w.close_key == kE);
    CHECK(w.place == EMF_UI_PLACE_CENTRE);
    CHECK(w.kind == EMF_WORLD_SERVER);
    CHECK(shows(w, "Active 1/2"));
    CHECK(text_at(w, "active.1") == "Fang");
    CHECK((flags_at(w, "active.2") & EMF_UI_EMPTY) != 0u);
    CHECK(text_at(w, "active.3") == "Level 20");
    CHECK((flags_at(w, "active.3") & EMF_UI_LOCKED) != 0u);
    CHECK(text_at(w, "active.4") == "Level 30");
    CHECK(shows(w, "Stable 2/8"));  // Tusk and Rex: the active Fang is in its slot only
    CHECK(row_at(w, "beast.Fang") == -1);
    CHECK(text_at(w, "beast.Tusk") == "Tusk (boar, loyalty 1, at home)");
    CHECK(text_at(w, "beast.Rex") == "Rex (hound, loyalty 1, at home)");
    for (const char* button : {"make_active", "store", "release"})  // nothing selected yet
        CHECK((flags_at(w, button) & EMF_UI_DISABLED) != 0u);
}

TEST_CASE("pack beast: the Beasts window has a Pack beast row (Call, then Dismiss); the llama is not in the stable's list") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    three_beasts(b);
    b.reply("beastmaster.give packllama");
    b.spawnable(1);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(shows(shown(b), "Pack beast"));
    CHECK(shows(shown(b), "Stable 2/8"));  // Tusk and Rex
    CHECK(row_at(shown(b), "beast.Pack llama") == -1);
    CHECK(text_at(shown(b), "pack") == "Call");
    click(b, "pack");
    CHECK(text_at(shown(b), "pack") == "Dismiss");
    click(b, "pack");
    CHECK(shows(shown(b), "Pack llama goes home."));
    CHECK(text_at(shown(b), "pack") == "Call");
}

TEST_CASE("stable: Make active puts the selected beast into a free slot; Store takes it out (sent home if out)") {
    BeastRig b;
    three_beasts(b);
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);
    b.seconds(1);
    const uint32_t fang = 1234;
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    click(b, "beast.Tusk");  // selecting a beast opens its tab
    CHECK(text_at(shown(b), "tab.beast") == "Tusk");
    CHECK((flags_at(shown(b), "tab.beast") & EMF_UI_SELECTED) != 0u);
    CHECK((flags_at(shown(b), "make_active") & EMF_UI_DISABLED) == 0u);
    CHECK((flags_at(shown(b), "store") & EMF_UI_DISABLED) != 0u);  // not active
    click(b, "make_active");
    CHECK(shows(shown(b), "Tusk is active."));
    click(b, "tab.stable");
    CHECK(text_at(shown(b), "active.2") == "Tusk");
    CHECK((flags_at(shown(b), "active.2") & EMF_UI_SELECTED) != 0u);  // still selected, in its slot now
    CHECK(row_at(shown(b), "beast.Tusk") == -1);  // not in the stable any more
    CHECK(shows(shown(b), "Active 2/2"));
    CHECK(shows(shown(b), "Tusk is active."));
    CHECK(b.saved().find("a 0x00000000000000aa Tusk") != std::string::npos);
    click(b, "beast.Rex");  // both slots taken
    click(b, "make_active");
    CHECK(shows(shown(b), "No free active slot: store a beast first."));
    CHECK(b.saved().find("a 0x00000000000000aa Rex") == std::string::npos);
    click(b, "tab.stable");
    click(b, "active.1");  // a slot selects its beast and opens its tab
    CHECK(text_at(shown(b), "tab.beast") == "Fang");
    click(b, "store");
    CHECK(shows(shown(b), "Fang goes to the stable."));
    click(b, "tab.stable");
    CHECK(text_at(shown(b), "active.1") == "Tusk");
    CHECK((flags_at(shown(b), "active.2") & EMF_UI_EMPTY) != 0u);
    CHECK(b.saved().find("a 0x00000000000000aa Fang") == std::string::npos);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), fang) != b.r.fake.destroyed.end());
    CHECK(text_at(shown(b), "beast.Fang") == "Fang (wolf, loyalty 1, at home)");
}

TEST_CASE("stable: Release needs a second click within 5 s, removes the beast (its body too when out) and frees its slot") {
    BeastRig b;
    three_beasts(b);
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);
    b.seconds(1);
    at_stable(b);
    press(b, kE);
    click(b, "beast.Fang");
    click(b, "release");
    CHECK(shows(shown(b), "Click Release again within 5 s to let Fang go for good."));
    CHECK(b.saved().find("Fang") != std::string::npos);
    b.seconds(6);  // too late: asks again
    click(b, "release");
    CHECK(shows(shown(b), "Click Release again within 5 s"));
    click(b, "release");
    CHECK(shows(shown(b), "Fang is gone: you let it go."));
    CHECK(b.saved().find("Fang") == std::string::npos);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) != b.r.fake.destroyed.end());
    CHECK(row_at(shown(b), "beast.Fang") == -1);
    CHECK((flags_at(shown(b), "active.1") & EMF_UI_EMPTY) != 0u);
    CHECK(shows(shown(b), "Stable 2/8"));
    for (const char* button : {"make_active", "store", "release"})  // the selection went with it
        CHECK((flags_at(shown(b), button) & EMF_UI_DISABLED) != 0u);
}

TEST_CASE("stable: the window redraws when a beast falls; once closed it is not drawn again") {
    BeastRig b;
    three_beasts(b);
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);
    b.seconds(1);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    auto tip = [&](const std::string& key) {
        const Fake::Win& w = shown(b);
        const int i = row_at(w, key);
        return i < 0 ? std::string("<none>") : w.tips[static_cast<size_t>(i)];
    };
    CHECK(tip("active.1") == "wolf, loyalty 1, out");
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.seconds(2);
    CHECK(tip("active.1").find("wolf, loyalty 1, rests ") == 0);
    CHECK(row_at(shown(b), "beast.Tusk") >= 0);
    click(b, "", EMF_UI_CLOSED);
    const size_t drawn = b.r.fake.window_updates.size();
    b.seconds(3);
    CHECK(b.r.fake.window_updates.size() == drawn);
}

TEST_CASE("stable: E away from a stable, or looking away from it, opens nothing") {
    BeastRig b;
    three_beasts(b);
    press(b, kE);  // no stable in the world
    CHECK(b.r.fake.windows.empty());
    stable_prop(b, 960, 0, 10, 3, nullptr);
    b.look(1, 0, 11.5, 0, 0);
    REQUIRE(b.reply("beastmaster.stable mark").rfind("Marked: ", 0) == 0);
    b.look(1, 0, 11.5, 0, 180);  // looking away
    press(b, kE);
    CHECK(b.r.fake.windows.empty());
    place(b.r.fake, 1, 0, 10, -6);  // 9 m away, looking at it
    b.look(1, 0, 11.5, -6, 0);
    press(b, kE);
    CHECK(b.r.fake.windows.empty());
}

namespace {
void set_level(BeastRig& b, uint32_t player, uint32_t level) {
    component<ecs::Level>(b.r.fake, player).dataStorage[0] = level;
}
bool noted(BeastRig& b, const std::string& part) {
    for (const auto& n : b.r.fake.notes)
        if (n.find(part) != std::string::npos) return true;
    return false;
}
// Tames the wild wolf 50 in front of player 1 (beaten down to 20 of 100).
void tame_wolf(BeastRig& b) {
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
}
}  // namespace

// The stable holds collection_max beasts besides the active ones (seen live: one wolf, active, showed "Stable 1/8"
// and was listed in the stable too).
TEST_CASE("stable: the Stable list and its count are the stored beasts; the active ones are only in their slots") {
    BeastRig b;
    three_beasts(b);  // Fang active, Tusk and Rex stored
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(shows(shown(b), "Stable 2/8"));
    CHECK(row_at(shown(b), "beast.Fang") == -1);
    CHECK(text_at(shown(b), "active.1") == "Fang");
    CHECK(text_at(shown(b), "beast.Tusk") == "Tusk (boar, loyalty 1, at home)");
    CHECK(b.reply("beastmaster.list").rfind("Your beasts (1 active, 2/8 in the stable):", 0) == 0);
}

// The game draws a slot's count as an amount: "Fang x4" reads as four of them.
TEST_CASE("1.37.0: no active slot of a beast carries a count; its loyalty is in the tooltip") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    const int i = row_at(shown(b), "active.1");
    REQUIRE(i >= 0);
    CHECK(text_at(shown(b), "active.1") == "Fang");
    CHECK(shown(b).widgets[static_cast<size_t>(i)].count == 0u);
    CHECK(shown(b).tips[static_cast<size_t>(i)] == "wolf, loyalty 1, at home");
}

TEST_CASE("stable: a full stable takes no more stored beasts, but a beast can still be tamed into a free active slot") {
    BeastRig b;  // level 10: two slots; Fang active, Tusk and Rex stored
    three_beasts(b);
    b.r.fake.settings["beastmaster.collection_max"] = "2";
    at_stable(b);
    CHECK(b.reply("beastmaster.store Fang") == "Your stable is full (2 beasts): release one first.");
    CHECK(b.saved().find("a 0x00000000000000aa Fang") != std::string::npos);  // still active
    CHECK(b.reply("beastmaster.give wolf") == "your stable is full (2 beasts)");
    tame_wolf(b);  // the second slot is free: it joins as active
    CHECK(noted(b, "You tamed a wolf: Wolf"));
    CHECK(b.saved().find("a 0x00000000000000aa Wolf") != std::string::npos);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(51, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame") == "Your stable is full (2 beasts): release one at a stable first.");  // both slots taken and the stable full
}

TEST_CASE("stable: two wolves can be out with two slots; one slot allows one beast out") {
    BeastRig b;  // level 10: two slots
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Wolf 2").find("comes") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 2);

    BeastRig one;
    set_level(one, 1, 5);  // one slot
    one.reply("beastmaster.give wolf");
    one.reply("beastmaster.give boar");
    one.spawnable(2);
    CHECK(one.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    one.seconds(11);
    CHECK(one.reply("beastmaster.call Boar") == "You have 1 beast out (1 active slot): dismiss one first.");
    CHECK(one.r.fake.spawns.size() == 1);
}

TEST_CASE("journal: it counts every kind a player has had once, also from an older save, and keeps it when the beast is gone") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa packllama 0 0 Lily\n");  // no u line
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    std::string j = b.reply("beastmaster.journal");
    CAPTURE(j);
    CHECK(j.find("Your journal: 1 of ") == 0);  // the pack llama is no kind of it
    CHECK(j.find("\nWolf 1/") != std::string::npos);
    CHECK(j.find("Not yet: ") != std::string::npos);
    b.reply("beastmaster.give white_wolf");
    b.reply("beastmaster.give white_wolf");
    at_stable(b);
    b.seconds(1);
    b.reply("beastmaster.release Fang");
    CHECK(b.reply("beastmaster.release Fang") == "Fang is gone: you let it go.");
    b.seconds(2);
    CHECK(b.reply("beastmaster.list").find("Fang") == std::string::npos);
    CHECK(b.saved().find("u 0x00000000000000aa packllama,white_wolf,wolf") != std::string::npos);
    CHECK(b.reply("beastmaster.journal").find("Your journal: 2 of ") == 0);
    const std::string saved = b.saved();
    BeastRig c;
    write(c.data, saved);
    c.r.fake.session = 2;
    fire_load(1);
    c.seconds(1);
    CHECK(c.reply("beastmaster.journal").find("Your journal: 2 of ") == 0);
    CHECK(c.reply("beastmaster.journal", 2, 0xBB).find("Your journal: 0 of ") == 0);  // each player their own
}

TEST_CASE("journal: a family's page lists its coats, had or not, and says which are only born") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    const std::string page = b.reply("beastmaster.journal wolf");
    CAPTURE(page);
    CHECK(page.find("Wolf 1/") == 0);
    CHECK(page.find("\n[x] Wolf") != std::string::npos);
    CHECK(page.find("\n[ ] White wolf") != std::string::npos);
    CHECK(page.find("\n[ ] Frost wolf (only born at a Breeding Den)") != std::string::npos);
    CHECK(b.reply("beastmaster.journal white wolf") == page);  // any of its coats
    CHECK(b.reply("beastmaster.journal unicorn") == "No kind of beast is called unicorn.");
}

TEST_CASE("journal: the Beasts window has a tab for it: a row for each family, its coats when pointed at") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    CHECK(text_at(shown(b), "tab.journal") == "Journal");
    CHECK((flags_at(shown(b), "tab.journal") & EMF_UI_SELECTED) == 0u);
    click(b, "tab.journal");
    CHECK((flags_at(shown(b), "tab.journal") & EMF_UI_SELECTED) != 0u);
    CHECK((flags_at(shown(b), "tab.stable") & EMF_UI_SELECTED) == 0u);
    CHECK(shows(shown(b), "Journal: 3 of "));
    CHECK(shows(shown(b), "Wolf 1/6: Wolf"));
    CHECK(shows(shown(b), "Fox 0/"));
    CHECK(row_at(shown(b), "make_active") == -1);  // nothing to do to a beast here
    click(b, "tab.stable");
    CHECK((flags_at(shown(b), "tab.stable") & EMF_UI_SELECTED) != 0u);
    click(b, "beast.Tusk");
    click(b, "tab.journal");
    CHECK((flags_at(shown(b), "tab.beast") & EMF_UI_SELECTED) == 0u);
    click(b, "tab.beast");
    CHECK((flags_at(shown(b), "tab.beast") & EMF_UI_SELECTED) != 0u);
}

TEST_CASE("journal: a beast of a new kind says so when it is tamed or given; a second one of the kind does not") {
    BeastRig b;
    place(b.r.fake, 2, 3, 10, 0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.gift Wolf");
    CHECK(b.reply("beastmaster.accept", 2, 0xBB).find("New in your journal: 1 of ") != std::string::npos);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.gift Wolf");
    const std::string second = b.reply("beastmaster.accept", 2, 0xBB);
    CHECK(second.find("is yours now") != std::string::npos);
    CHECK(second.find("journal") == std::string::npos);
}

// ---- milestones (milestones.lua) ----
namespace {
const std::string kMine = "0x00000000000000aa";
// A rig with `text` as its world's data, loaded.
struct GoalRig : BeastRig {
    explicit GoalRig(const std::string& text, const std::map<std::string, std::string>& settings = {}) : BeastRig(settings) {
        write(data, text);
        r.fake.session = 2;
        fire_load(1);
        seconds(1);
    }
    int notes_with(const std::string& part) {
        int n = 0;
        for (const auto& t : r.fake.notes) n += t.find(part) != std::string::npos;
        return n;
    }
    std::string page() { return reply("beastmaster.journal milestones"); }
};
std::string kinds_line(const std::string& kinds) { return "u " + kMine + " " + kinds + "\n"; }
const std::string kFive = "boar,hound,rat,sabretooth,wolf";
}  // namespace

TEST_CASE("milestones: a save of an older version gets what it proves in one message, some seconds after its player came") {
    GoalRig b("b " + kMine + " wolf 0 0 Fang\nl " + kMine + " Fang\ny " + kMine + " 450 Fang\nb " + kMine + " wolf 0 0 Pip\nf " +
              kMine + " wolf:A,wolf:B Pip\n" + kinds_line(kFive + ",stormcrest") + "s 1\n");
    b.seconds(8);
    CHECK(b.notes_with("ilestone") == 0);  // the screen may still be loading
    b.seconds(12);
    CHECK(b.notes_with("ilestone") == 1);
    CHECK(b.noted("You reached 5 milestones with what you did so far: Beast Friend, Alpha Tamer, Breeder and 2 more. Your rewards: "
                  "1 more place in your stable; parents rest 12 game hours less from pairing. See your Journal."));  // happiness is off here
    CHECK(says(b.saved(), "ms " + kMine + " alpha,bond,breeder,friend,legend"));
    b.seconds(30);
    CHECK(b.notes_with("ilestone") == 1);
    const std::string saved = b.saved();
    GoalRig c(saved);
    c.seconds(30);
    CHECK(c.notes_with("ilestone") == 0);  // kept: not told again
    CHECK(c.page().find("Milestones: 5 of 10, your title: Legend Seeker. Yours so far: ") == 0);
}

TEST_CASE("milestones: they stay when the beast is gone, a gift proves none, and one a newer version knows is kept") {
    GoalRig b("b " + kMine + " wolf 0 0 Fang\nl " + kMine + " Fang\np " + kMine + " t 0x00000000000000bb Fang\ny " + kMine +
              " 450 Fang\nms " + kMine + " breeder,moonwalker\n");
    b.seconds(20);
    CHECK(b.notes_with("ilestone") == 0);
    CHECK(says(b.saved(), "ms " + kMine + " breeder,moonwalker"));
    const std::string page = b.page();
    CAPTURE(page);
    CHECK(says(page, "Milestones: 1 of 10, your title: Breeder"));
    CHECK(says(page, "\n[x] Breeder: Breed a young one. Reward: parents rest 12 game hours less from pairing."));
    CHECK(says(page, "\n[ ] Beast Friend 1/5: Have had 5 kinds of beast."));
    CHECK(says(page, "\n[ ] Alpha Tamer 0/1: "));
    CHECK(says(page, "\n[ ] Sworn Friend 0/10: "));
    CHECK(says(page, "\n[ ] Bloodline 1/6: Have had every coat of one family (nearest: Wolf)."));
    CHECK(std::count(page.begin(), page.end(), '\n') == 10);
    CHECK(says(b.reply("beastmaster.journal"), "\nMilestones: 1 of 10, your title: Breeder. "));
    CHECK(says(b.reply("beastmaster.journal"), "\nTo reach: Beast Friend 1/5, Alpha Tamer 0/1, Collector 1/15, "));
    CHECK(says(b.reply("beastmaster.journal milestones", 2, 0xBB), "Milestones: 0 of 10\n"));  // each player their own
}

TEST_CASE("milestones: one reached in play is told by itself with its reward; the player who joined gets theirs too") {
    GoalRig b(kinds_line("boar,hound,rat,wolf") + "u 0x00000000000000bb " + kFive + "\n", {{"happiness", "1"}});
    b.seconds(20);
    CHECK(b.notes_with("ilestone") == 0);
    bool told = false;
    for (const auto& [player, text] : b.r.fake.tells) {
        if (!says(text, "ilestone")) continue;
        CHECK(player == 2u);
        told = says(text, "Milestone reached: Beast Friend.");
    }
    CHECK(told);
    b.reply("beastmaster.give sabretooth");
    b.seconds(3);
    CHECK(b.noted("Milestone reached: Beast Friend. Your reward: a treat's happy time is 10 min longer."));
    CHECK(says(b.saved(), "ms " + kMine + " friend\nms 0x00000000000000bb friend"));
}

TEST_CASE("milestones: places in the stable: more beasts fit, on every screen; off or at 0 none do, and no beast is lost") {
    std::string text = "ms " + kMine + " collector,legend\ns 1\n";
    for (int i = 0; i < 9; ++i) text += "b " + kMine + " wolf 0 0 W" + std::string(1, static_cast<char>('A' + i)) + "\n";
    {
        GoalRig b(text);
        CHECK(says(b.reply("beastmaster.list"), "9/10 in the stable"));
        CHECK(says(b.reply("beastmaster.give wolf"), "added"));
        CHECK(says(b.reply("beastmaster.give wolf"), "your stable is full (10 beasts)"));
        at_stable(b);
        press(b, kE);
        CHECK(shows(shown(b), "Stable 10/10"));
    }
    GoalRig off(text, {{"milestone_rewards", "0"}});
    CHECK(says(off.reply("beastmaster.list"), "9/8 in the stable"));
    CHECK(says(off.reply("beastmaster.give wolf"), "your stable is full (8 beasts)"));
    CHECK_FALSE(says(off.page(), "eward"));
    CHECK(says(off.page(), "[x] Collector: Have had 15 kinds of beast.\n"));
    GoalRig none(text, {{"milestone_places", "0"}});
    CHECK(says(none.reply("beastmaster.give wolf"), "your stable is full (8 beasts)"));
}

TEST_CASE("milestones: with the rewards off they are still reached and told, without a reward") {
    GoalRig b(kinds_line(kFive), {{"happiness", "1"}, {"milestone_rewards", "0"}});
    b.seconds(20);
    CHECK(b.noted("Milestone reached: Beast Friend."));
}

TEST_CASE("milestones: every coat of a family, and every kind") {
    GoalRig b(kinds_line("crimson_snake,golden_snake,snake"));
    b.seconds(20);
    CHECK(b.notes_with("ilestone") == 0);
    CHECK(says(b.page(), "Bloodline 3/4: Have had every coat of one family (nearest: Snake)"));
    b.reply("beastmaster.give albino_snake");
    b.seconds(3);
    CHECK(b.noted("Milestone reached: Bloodline. Your reward: parents rest 12 game hours less from pairing."));
    const std::string mod = slurp(std::filesystem::path(EMF_SOURCE_DIR) / "mods/beastmaster/mod.json");  // a portrait of every kind
    const std::regex key("\"beastmaster\\.(\\w+)\"");
    std::string kinds;
    for (std::sregex_iterator it(mod.begin(), mod.end(), key), end; it != end; ++it) kinds += (kinds.empty() ? "" : ",") + (*it)[1].str();
    GoalRig c(kinds_line(kinds));
    c.seconds(20);
    CHECK(says(c.saved(), "ms " + kMine + " bloodline,collector,friend,keeper,legend,master"));
    CHECK(says(c.page(), "your title: Beastmaster. Yours so far: 4 more places in your stable; "));
}

TEST_CASE("milestones: the Beasts window's Journal shows how far each one is") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    click(b, "tab.journal");
    CHECK(shows(shown(b), "Milestones: 0 of 10"));
    CHECK(shows(shown(b), "Beast Friend 3/5"));
    CHECK(shows(shown(b), "Beastmaster 3/"));
}

TEST_CASE("call all: as many beasts as there are free slots come at once; the resting and the pack beast stay home") {
    BeastRig b;  // level 10: two slots
    write(b.data, "b 0x00000000000000aa packllama 0 0 Lily\nb 0x00000000000000aa wolf 40 0 Fang\n"
                  "b 0x00000000000000aa boar 0 0 Tusk\nb 0x00000000000000aa hound 0 0 Rex\nb 0x00000000000000aa wolf 0 0 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.spawnable(4);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    const auto w = b.r.fake.wheels[0];
    REQUIRE(index_of(w.items, "Call all") >= 0);
    w.cb(kClient, index_of(w.items, "Call all"), w.user);
    b.seconds(1);
    CHECK(b.r.fake.spawns.size() == 2);
    CHECK(b.noted("Tusk the boar comes.\nRex the hound comes."));
    CHECK(b.reply("beastmaster.call all") == "You have 2 beasts out (2 active slots): dismiss one first.");
    b.reply("beastmaster.dismiss Tusk");
    CHECK(b.reply("beastmaster.call all").find("Calling again needs a moment") != std::string::npos);  // a call like any other
    press(b, VK_F3);  // one free slot: no Call all
    REQUIRE(b.r.fake.wheels.size() == 2);
    CHECK(index_of(b.r.fake.wheels[1].items, "Call all") < 0);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call all") == "Tusk the boar comes.");
}

TEST_CASE("call all: each beast costs its mana; the ones it does not reach for stay home, and the player hears why") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.spawnable(2);
    b.r.fake.attrs[{1, EMF_ATTR_MANA}] = 20;
    const std::string said = b.reply("beastmaster.call all");
    CHECK(said.find("Wolf the wolf comes.\nNot enough mana: calling costs") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 1);
    BeastRig none;
    CHECK(none.reply("beastmaster.call all") == "You have no beast at home that can come now.");
}

TEST_CASE("stable: before a stable any beast can be called; after it only active ones (a stored one says to make it active at a stable)") {
    BeastRig b;  // level 10: two slots
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "b 0x00000000000000aa hound 0 0 Rex\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.spawnable(2);
    CHECK(b.reply("beastmaster.call Rex").find("comes") != std::string::npos);  // no stable yet: any beast
    b.reply("beastmaster.dismiss Rex");
    at_stable(b);  // the world's first stable: Fang and Tusk (list order) take the two slots
    b.seconds(1);
    CHECK(b.saved().find("s 1") != std::string::npos);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Rex") == "Rex is in the stable: make it active at a stable (an animal bed in your base).");
    CHECK(b.reply("beastmaster.call Tusk").find("comes") != std::string::npos);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Call Fang") >= 0);
    CHECK(index_of(b.r.fake.wheels[0].items, "Call Rex") < 0);  // stored: not on the wheel
}

TEST_CASE("pack beast: `pack` calls the pack llama or sends it home; with a stable it is on the wheel and not in the stable's count") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    CHECK(b.reply("beastmaster.pack").find("Pack beasts come with the wilds pack") != std::string::npos);  // no harness item
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "b 0x00000000000000aa hound 0 0 Rex\nb 0x00000000000000aa packllama 0 0 Pack llama\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.spawnable(3);
    at_stable(b);  // Fang and Tusk take the two active slots
    b.seconds(1);
    CHECK(b.reply("beastmaster.list").find("(2 active, 1/") != std::string::npos);  // Rex in the stable; the llama apart
    CHECK(b.reply("beastmaster.pack").find("comes") != std::string::npos);
    CHECK(b.reply("beastmaster.pack") == "Pack llama goes home.");
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Call Pack llama") >= 0);  // not an active beast, still on the wheel
}

TEST_CASE("stable: a beast tamed with no free slot leaves: home before a stable, to the stable after") {
    BeastRig home;
    set_level(home, 1, 5);  // one slot
    home.reply("beastmaster.give boar");
    home.spawnable(1);
    REQUIRE(home.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    tame_wolf(home);
    CHECK(noted(home, "You tamed a wolf: Wolf. It goes home: you can have 1 beast out, 2 from level 10."));
    CHECK(contains(home.r.fake.destroyed, 50));
    CHECK(home.reply("beastmaster.list").find("2. Wolf - wolf, loyalty 1, at home") != std::string::npos);

    BeastRig full;
    set_level(full, 1, 5);
    write(full.data, "b 0x00000000000000aa boar 0 0 Tusk\na 0x00000000000000aa Tusk\ns 1\n");
    full.r.fake.session = 2;
    fire_load(1);
    full.seconds(1);
    tame_wolf(full);
    CHECK(noted(full, "You tamed a wolf: Wolf. It goes to your stable: you can have 1 active beast, 2 from level 10."));
    CHECK(contains(full.r.fake.destroyed, 50));
    CHECK(full.saved().find("a 0x00000000000000aa Wolf") == std::string::npos);

    BeastRig free;  // level 10: a second slot is free
    write(free.data, "b 0x00000000000000aa boar 0 0 Tusk\na 0x00000000000000aa Tusk\ns 1\n");
    free.r.fake.session = 2;
    fire_load(1);
    free.seconds(1);
    tame_wolf(free);
    CHECK(noted(free, "You tamed a wolf: Wolf"));
    CHECK_FALSE(contains(free.r.fake.destroyed, 50));
    const std::string kept = free.saved();
    CAPTURE(kept);
    CHECK(kept.find("a 0x00000000000000aa Wolf") != std::string::npos);
    CHECK(free.reply("beastmaster.list").find("2. Wolf - wolf, loyalty 1, out") != std::string::npos);
}

TEST_CASE("stable: a 1.5.0 save: beasts out beyond the slots go home, all stay callable; at the first stable the beasts out become active, then list order") {
    BeastRig one;
    set_level(one, 1, 5);  // one slot
    write(one.data, "b 0x00000000000000aa wolf 0 1 Fang\nb 0x00000000000000aa boar 0 1 Tusk\n"
                    "b 0x00000000000000aa hound 0 0 Rex\n");
    one.spawnable(2);
    one.r.fake.session = 2;
    fire_load(1);
    one.seconds(2);
    CHECK(one.r.fake.spawns.size() == 1);  // Fang comes back; Tusk goes home
    CHECK(one.reply("beastmaster.list").find("2. Tusk - boar, loyalty 1, at home") != std::string::npos);
    one.reply("beastmaster.dismiss Fang");
    CHECK(one.reply("beastmaster.call Rex").find("comes") != std::string::npos);  // nothing lost, all callable
    at_stable(one);
    one.seconds(1);
    CHECK(one.saved().find("a 0x00000000000000aa Rex") != std::string::npos);  // the one out
    CHECK(one.saved().find("a 0x00000000000000aa Fang") == std::string::npos);
    CHECK(one.saved().find("a 0x00000000000000aa Tusk") == std::string::npos);

    BeastRig three;
    set_level(three, 1, 25);  // three slots
    write(three.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 1 Tusk\n"
                      "b 0x00000000000000aa hound 0 0 Rex\nb 0x00000000000000aa sabretooth 0 1 Moss\n");
    three.spawnable(2);
    three.r.fake.session = 2;
    fire_load(1);
    three.seconds(2);
    REQUIRE(three.r.fake.spawns.size() == 2);
    at_stable(three);
    three.seconds(1);
    for (const char* name : {"Tusk", "Moss", "Fang"})
        CHECK(three.saved().find(std::string("a 0x00000000000000aa ") + name) != std::string::npos);
    CHECK(three.saved().find("a 0x00000000000000aa Rex") == std::string::npos);
}

namespace {
// Player 2's beasts from a save: Grey (wolf, active), Hog (boar); a built stable 3 m from player 2 (at 30, 10, 0).
void guest_at_stable(BeastRig& b) {
    write(b.data, "b 0x00000000000000bb wolf 0 0 Grey\nb 0x00000000000000bb boar 0 0 Hog\n"
                  "a 0x00000000000000bb Grey\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    flame_altar(b, 900, 30, 0);
    stable_prop(b, 961, 33, 10, 0);
    b.seconds(32);  // the next search of the world finds it
}
}  // namespace

TEST_CASE("stable: a joined player makes a beast active and stores it by chat near a stable; away from one they are told to go to a stable") {
    BeastRig b;
    guest_at_stable(b);
    CHECK(b.reply("beastmaster.active Hog", 2, 0xBB) == "Hog is active.");
    CHECK(b.saved().find("a 0x00000000000000bb Hog") != std::string::npos);
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("2. Hog - boar, loyalty 1, at home, active") != std::string::npos);
    CHECK(b.reply("beastmaster.active 2", 2, 0xBB) == "Hog is active already.");
    CHECK(b.reply("beastmaster.store 1", 2, 0xBB) == "Grey goes to the stable.");
    CHECK(b.reply("beastmaster store Grey", 2, 0xBB) == "Grey is in the stable already.");  // a word of /beastmaster
    CHECK(b.saved().find("a 0x00000000000000bb Grey") == std::string::npos);
    place(b.r.fake, 2, 60, 10, 0);  // 27 m from it
    CHECK(b.reply("beastmaster.active Grey", 2, 0xBB) == "Go to a stable (within 10 m) to do that.");
    CHECK(b.reply("beastmaster.active Wolfie", 2, 0xBB) == "No such beast (/beastmaster list shows yours).");
}

TEST_CASE("stable: chat release needs the same command again within 10 s") {
    BeastRig b;
    guest_at_stable(b);
    CHECK(b.reply("beastmaster.release Hog", 2, 0xBB) == "Type the same command again within 10 s to let Hog go for good.");
    b.seconds(11);  // too late: asks again
    CHECK(b.reply("beastmaster.release Hog", 2, 0xBB) == "Type the same command again within 10 s to let Hog go for good.");
    CHECK(b.reply("beastmaster.release Grey", 2, 0xBB).rfind("Type the same command again", 0) == 0);  // another beast
    CHECK(b.reply("beastmaster.release Hog", 2, 0xBB).rfind("Type the same command again", 0) == 0);   // asks again
    CHECK(b.reply("beastmaster.release Hog", 2, 0xBB) == "Hog is gone: you let it go.");
    CHECK(b.saved().find("Hog") == std::string::npos);
    CHECK(b.reply("beastmaster.release Hog", 2, 0xBB) == "No such beast (/beastmaster list shows yours).");
}

TEST_CASE("stable: a change saved more than 2 s of real time after the rig's last tick still lands (the rig's file clock)") {
    // the flake this pins: the world-data file once went by the wall clock, so a slow test machine between two ticks
    // made save_world_data refuse and the file kept the old text
    BeastRig b;
    guest_at_stable(b);
    Sleep(2100);
    CHECK(b.reply("beastmaster.active Hog", 2, 0xBB) == "Hog is active.");
    CHECK(b.saved().find("a 0x00000000000000bb Hog") != std::string::npos);
}

TEST_CASE("stable: a release asked before the world loaded again needs asking again") {
    BeastRig b;
    guest_at_stable(b);
    REQUIRE(b.reply("beastmaster.release Hog", 2, 0xBB).rfind("Type the same command again", 0) == 0);
    b.r.fake.session = 3;  // the world loads again (its data as saved), within the 10 s
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.release Hog", 2, 0xBB).rfind("Type the same command again", 0) == 0);
    CHECK(b.saved().find("Hog") != std::string::npos);
}

TEST_CASE("stable: a bed out of the host's sight still counts while the server world has it; a guest uses it there") {
    BeastRig b;
    write(b.data, "b 0x00000000000000bb wolf 0 0 Grey\nb 0x00000000000000bb boar 0 0 Hog\n"
                  "a 0x00000000000000bb Grey\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    flame_altar(b, 900, 30, 0);
    stable_prop(b, 961, 33, 10, 0, nullptr);  // the bed; its model is on the client world while the host sees it
    const auto model = guid_bytes(kStableModel);
    bool seen = true;
    auto step_both = [&](int secs) {
        for (int i = 0; i < secs * 60; ++i) {
            if (seen) b.r.fake.templates[{ecs::ModelResource::kHash, 961}] = model;
            b.host->tick(kClient);
            b.r.fake.templates.erase({ecs::ModelResource::kHash, 961});
            b.r.fake.tick += 1;
            b.host->tick(kServer);
        }
    };
    step_both(10);
    REQUIRE(b.reply("beastmaster.stable list").find("1. Animal bed at 33, 10, 0") != std::string::npos);
    place(b.r.fake, 1, 600, 10, 0);  // the host goes far away: the client world no longer shows the bed
    seen = false;
    step_both(40);
    CHECK(b.reply("beastmaster.stable list").find("1. Animal bed at 33, 10, 0") != std::string::npos);
    CHECK(b.reply("beastmaster.active Hog", 2, 0xBB) == "Hog is active.");  // the guest beside it
    remove_entity(b.r.fake, 961);  // taken down while the host is away: gone at the server world's next search
    step_both(35);
    CHECK(b.reply("beastmaster.stable list").rfind("No stable in this world now", 0) == 0);
}

TEST_CASE("stable: before the world has a stable the wheel says what to build; a stored beast's refusal says what a stable is") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    const int hint = index_of(b.r.fake.wheels[0].items, "Stable: animal bed");
    REQUIRE(hint >= 0);
    b.r.fake.wheels[0].cb(kClient, hint, b.r.fake.wheels[0].user);
    b.seconds(1);
    CHECK(noted(b, "Build an animal bed (the straw bed for farm animals) in your base"));
    three_beasts(b);  // a world that has had a stable; Tusk is stored
    at_stable(b);
    b.seconds(1);
    b.r.fake.wheels.clear();
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Stable: animal bed") < 0);
    CHECK(b.reply("beastmaster.call Tusk") ==
          "Tusk is in the stable: make it active at a stable (an animal bed in your base).");
}

// The beasts pack's Stable and Large Stable (tools/models/packs/beastmaster_stable.lua): their render models of their
// own, and the Stable's item.
constexpr const char* kOwnStableModel = "1a49170a-b3d2-498d-9062-8946f6469613";
constexpr const char* kLargeOwnStableModel = "5879f304-0050-4ecb-96f4-5cc0e66155d9";
constexpr uint32_t kStableItem = 0x5AB1E0u;

TEST_CASE("stable: the beasts pack's Stable (its own model) in a base is a stable named Stable") {
    BeastRig b;
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0, kOwnStableModel);
    b.seconds(32);  // the next search of the world
    CHECK(b.reply("beastmaster.stable list").find("1. Stable at 5, 10, 0 (5 m from you)") != std::string::npos);
}

TEST_CASE("stable: the beasts pack's Large Stable (its own model) in a base is a stable named Large Stable") {
    BeastRig b;
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0, kLargeOwnStableModel);
    b.seconds(32);
    CHECK(b.reply("beastmaster.stable list").find("1. Large Stable at 5, 10, 0 (5 m from you)") != std::string::npos);
}

TEST_CASE("stable: with the beasts pack's Stable item the hints name the Stable crafted at the Workbench, besides the "
          "animal bed") {
    BeastRig b;
    b.r.fake.item_names[kStableItem] = "Prop_Beastmaster_Stable";
    CHECK(b.reply("beastmaster.stable list") == "No stable in this world yet: build a Stable or a Large Stable (crafted "
                                                 "at the Workbench) or an animal bed in your base, or mark a prop with "
                                                 "beastmaster.stable mark.");
    b.reply("beastmaster.give wolf");
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Stable: animal bed") < 0);
    const int hint = index_of(b.r.fake.wheels[0].items, "Stable: Workbench");
    REQUIRE(hint >= 0);
    b.r.fake.wheels[0].cb(kClient, hint, b.r.fake.wheels[0].user);
    b.seconds(1);
    CHECK(noted(b, "Build a Stable or a Large Stable (crafted at the Workbench) or an animal bed in your base"));
    three_beasts(b);  // Tusk is stored
    at_stable(b);
    b.seconds(1);
    CHECK(b.reply("beastmaster.call Tusk") ==
          "Tusk is in the stable: make it active at a stable (a Stable, a Large Stable or an animal bed in your base).");
}

TEST_CASE("stable: without the beasts pack the Stable's item is looked up at most once a minute (the wheel is built every "
          "second while the world has no stable)") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.seconds(130);
    CHECK(b.r.fake.item_lookups["Prop_Beastmaster_Stable"] >= 1);
    CHECK(b.r.fake.item_lookups["Prop_Beastmaster_Stable"] <= 4);
}

TEST_CASE("stable: a player whose level cannot be read yet keeps their beasts out (no slot trimming on a level of 0)") {
    BeastRig b;
    set_level(b, 1, 25);  // three slots
    write(b.data, "b 0x00000000000000aa wolf 0 1 Fang\nb 0x00000000000000aa boar 0 1 Tusk\n"
                  "b 0x00000000000000aa hound 0 1 Rex\n");
    b.spawnable(3);
    b.r.fake.components.erase({ecs::Level::kHash, 1});  // not there yet (a player who just joined or loaded)
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(3);
    CHECK(b.r.fake.spawns.size() == 3);
    CHECK(b.reply("beastmaster.list").find("goes home") == std::string::npos);
    set_level(b, 1, 25);
    b.seconds(2);
    CHECK(b.reply("beastmaster.list").find("3. Rex - hound, loyalty 1, out") != std::string::npos);
}
TEST_CASE("beastmaster: each beast out has its own Dismiss item, Dismiss all comes with two out; /beastmaster dismiss alone sends all home") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.spawnable(2);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    b.seconds(2);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    const auto w = b.r.fake.wheels[0];
    for (const char* a : {"Dismiss Wolf", "Dismiss Boar", "Dismiss all"}) CHECK_MESSAGE(index_of(w.items, a) >= 0, a);
    w.cb(kClient, index_of(w.items, "Dismiss Wolf"), w.user);
    b.seconds(1);
    CHECK(b.noted("Wolf goes home"));
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("Wolf - wolf, loyalty 1, at home") != std::string::npos);
    CHECK(list.find("Boar - boar, loyalty 1, out") != std::string::npos);
    press(b, VK_F3);  // one out: its own item, no Dismiss all
    REQUIRE(b.r.fake.wheels.size() == 2);
    CHECK(index_of(b.r.fake.wheels[1].items, "Dismiss Boar") >= 0);
    CHECK(index_of(b.r.fake.wheels[1].items, "Dismiss all") < 0);
    CHECK(index_of(b.r.fake.wheels[1].items, "Dismiss Wolf") < 0);
    CHECK(b.reply("beastmaster.dismiss").find("Boar goes home") != std::string::npos);  // no name: all
    CHECK(b.reply("beastmaster.dismiss all").find("No beast of yours is out") != std::string::npos);
    // the help says how
    const std::string help = b.reply("beastmaster");
    CHECK(help.find("dismiss") != std::string::npos);
    CHECK(help.find("all") != std::string::npos);
    bool told = false;
    for (const auto& c : b.r.fake.commands)
        if (c.name == "beastmaster.dismiss") told = c.help.find("all") != std::string::npos && c.help.find("nothing") != std::string::npos;
    CHECK(told);
}

TEST_CASE("beastmaster: a guest's /beastmaster call acts on the guest's own beasts") {
    BeastRig b;
    b.reply("beastmaster.give wolf");  // the host's Wolf
    write(b.data, "b 0x00000000000000aa wolf 0 0 Wolf\nb 0x00000000000000bb boar 0 0 Grunt\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.spawnable(1);
    CHECK(b.reply("beastmaster.call Wolf", 2, 0xBB).find("No such beast") != std::string::npos);  // not theirs
    CHECK(b.reply("beastmaster.call Grunt", 2, 0xBB).find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(std::abs(b.r.fake.spawns[0].x - 30.0) <= 3.0);  // beside the guest at (30, 10, 0)
    CHECK(b.added(2, EMF_ATTR_MANA, -15));
}

namespace {
constexpr const char* kBearTemplate = "b3a7c2e1-5f4d-4c8b-9e21-7a0d4b6e2f02";
constexpr const char* kAurochsTemplate = "d5f2b8e3-7c4a-4e9f-8b21-6a3c8d4e0f02";  // the beasts pack's
size_t logged(const Fake& f, const std::string& needle) {
    size_t n = 0;
    for (const auto& l : f.log) n += l.find(needle) != std::string::npos;
    return n;
}
// The beasts pack's rare snakes (a wild snake is one now and then): missing, for the tests of the plain picks.
void no_rare_snakes(Fake& f) {
    for (const char* t : {"d4c87337-8c53-41df-8488-8079046e1512", "d4c87337-8c53-41df-8488-8079046e1522",
                          "d4c87337-8c53-41df-8488-8079046e1532"})
        f.missing_templates.insert(guid_bytes(t));
}
}  // namespace

TEST_CASE("wild bears: one spawns 50-70 m from a player when none exists; none when the pack is missing") {
    BeastRig b({{"wild_bear_minutes", "1"}});
    b.r.fake.missing_templates.insert(guid_bytes(kAurochsTemplate));  // only the bear pack: the bear every time
    b.r.fake.missing_templates.insert(guid_bytes("d4c87337-8c53-41df-8488-8079046e1502"));  // (no beasts pack snake)
    no_rare_snakes(b.r.fake);
    b.spawnable(3);
    b.seconds(30);
    CHECK(b.r.fake.spawns.empty());  // not before a minute of play
    b.seconds(31);
    REQUIRE(b.r.fake.spawns.size() == 1);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.4f;  // the pack's bear (seen in game: 1.40)
    const auto s = b.r.fake.spawns[0];
    CHECK(guid_text(s.guid) == kBearTemplate);
    CHECK(s.y == doctest::Approx(12.0));  // the player's height + 2 m
    const double d1 = std::hypot(s.x - 0.0, s.z - 0.0), d2 = std::hypot(s.x - 30.0, s.z - 0.0);
    CHECK(((d1 >= 50.0 && d1 <= 70.0) || (d2 >= 50.0 && d2 <= 70.0)));
    CHECK(teleports_of(b.r.fake, 1234) == 0);  // not at once: the game refuses a creature that is not set up yet
    b.seconds(2);
    REQUIRE(teleports_of(b.r.fake, 1234) == 1);  // then onto the ground there
    CHECK((b.r.fake.teleports.back().flags & EMF_TELEPORT_FIND_GROUND) != 0);
    CHECK(b.faction(1234) == kWildBeast);  // wild: tamed like any beast
    CHECK(b.r.fake.components[{ecs::Level::kHash, 1234}][8] == 10);  // at the player's level
    b.seconds(60);
    CHECK(b.r.fake.spawns.size() == 1);  // one at a time
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // killed
    b.seconds(61);
    CHECK(b.r.fake.spawns.size() == 2);

    // without the bear pack the game has no bear: wild bears switch off, with one log line
    BeastRig m({{"wild_bear_minutes", "1"}});
    m.r.fake.spawn_fails = true;
    m.seconds(200);
    CHECK(m.r.fake.spawns.empty());
    CHECK(logged(m.r.fake, "wild bears") == 1);

    // and the setting switches them off
    BeastRig off({{"wild_bears", "false"}, {"wild_bear_minutes", "1"}});
    off.spawnable(1);
    off.seconds(200);
    CHECK(off.r.fake.spawns.empty());
}

// Health's attribute storage (seen in game): [0] health, [1] min, [2] Health_Max_Base (the game sets it from the level),
// [3] Health_Max_Adder, ..., [7] the maximum (base + adder, computed by the game).
TEST_CASE("beastmaster: a called bear's health adder keeps its maximum at its role, 2.2x the game's base, also after a level change; a wolf at 1.2x") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    b.reply("beastmaster.give bear");
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    auto& bear = component<ecs::Health>(b.r.fake, 1234);
    auto& wolf = component<ecs::Health>(b.r.fake, 1235);
    CHECK(b.reply("beastmaster.call Bear").find("comes") != std::string::npos);
    b.seconds(2);
    CHECK(bear.dataStorage[3] == 0);  // no base yet: nothing to multiply
    bear.dataStorage[2] = 34;         // the game's base at level 1 (the earlygame wolf's)
    b.seconds(1);
    CHECK(bear.dataStorage[3] == 41);  // 34 x 1.2 = 40.8: 75 = 2.2 x 34 (a tamed bear's role, not the wild 2.5)
    bear.dataStorage[2] = 65;          // the game rescaled it to a new level
    b.seconds(2);
    CHECK(bear.dataStorage[3] == 78);  // 65 x 1.2
    wolf.dataStorage[2] = 34;
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    CHECK(wolf.dataStorage[3] == 7);  // 34 x 0.2 = 6.8: the wolf's role, 1.2x
}

TEST_CASE("beastmaster: /beastmaster <word> in the chat runs the players' commands; no word or an unknown one lists them") {
    BeastRig b;
    write(b.data, "b 0x00000000000000bb boar 0 0 Grunt\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.spawnable(1);
    CHECK(b.reply("beastmaster list", 2, 0xBB).find("1. Grunt - boar") != std::string::npos);
    CHECK(b.reply("beastmaster call Grunt", 2, 0xBB).find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(std::abs(b.r.fake.spawns[0].x - 30.0) <= 3.0);  // beside the guest
    for (const char* asked : {"beastmaster", "beastmaster fly"}) {
        const std::string help = b.reply(asked, 2, 0xBB);
        for (const char* word : {"list", "tame", "feed", "call", "dismiss", "attack"})
            CHECK_MESSAGE(help.find(word) != std::string::npos, asked, " ", word);
        CHECK(help.find("give") == std::string::npos);  // the host's console only
    }
}

TEST_CASE("beastmaster: with nothing under the crosshair, tame takes the nearest weakened beast within 8 m and feed the nearest beast") {
    BeastRig b;
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    b.look(1, 0, 10.5, 0, 180);                              // looking away from them all (-z)
    b.beast(50, kWolfGraph, 3, 1, kWildBeast, 100, 100);    // beside you, healthy
    b.beast(51, kWolfGraph, -4, 2, kWildBeast, 20, 100);    // beside you, beaten down
    b.beast(52, kWolfGraph, 0, 12, kWildBeast, 10, 100);    // beaten down, but 12 m away
    CHECK(b.reply("beastmaster.tame").find("Taming the wolf") != std::string::npos);
    b.seconds(4);
    CHECK(b.faction(51) == kPlayerAlly);
    CHECK(b.faction(50) == kWildBeast);
    CHECK(b.faction(52) == kWildBeast);
    CHECK(b.reply("beastmaster.feed").find("You offer the wolf") != std::string::npos);  // the healthy one beside you
    REQUIRE(b.r.fake.takes.size() == 1);
    b.r.fake.attrs[{50, EMF_ATTR_HEALTH}] = 100;
    place(b.r.fake, 50, 0, 10, 20);                          // gone far away: nothing near to tame
    b.seconds(11);
    CHECK(b.reply("beastmaster.tame").find("no beast to tame") != std::string::npos);
}

TEST_CASE("beastmaster: attack with nothing under the crosshair goes for the creature that hit you in the last 10 s") {
    BeastRig b;
    wolf_out(b);
    b.look(1, 0, 10.5, 0, 180);
    b.beast(60, "00000000-0000-0000-0000-000000000099", 0, 6, 4 /* Scavenger */, 100, 100);
    armed(b, 1234);
    CHECK(b.reply("beastmaster.attack").find("No monster where you look") != std::string::npos);  // behind; nothing hit you
    deliver(b.r.fake, "HitEvent", hit_event(60, 1));
    b.seconds(1);
    CHECK(b.reply("beastmaster.attack").find("Your beasts attack") != std::string::npos);
    CHECK(ordered(b, 1234) == 60u);
    b.seconds(11);
    CHECK(b.reply("beastmaster.attack").find("No monster where you look") != std::string::npos);  // forgotten after 10 s
}

TEST_CASE("beastmaster: a bear is the sabretooth's graph at 1.4x scale (the pack's ScaleComponent); a game sabretooth is a sabretooth") {
    BeastRig b;
    const char* sabre = "9c1b120e-4901-495c-9cc0-5de134fbe140";
    b.beast(1234, sabre, 2, 2, kWildBeast, 20, 100);  // a wild bear: it came to you, and you beat it down
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.4f;
    b.look(1, 0, 10.5, 0, 45);
    CHECK(b.reply("beastmaster.tame").find("Taming the bear") != std::string::npos);
    b.seconds(4);
    CHECK(b.reply("beastmaster.list").find("1. Bear - bear, loyalty 1, out") != std::string::npos);
    b.beast(70, sabre, -2, 2, kWildBeast, 20, 100);  // a game sabretooth: no ScaleComponent
    CHECK(b.reply("beastmaster.tame").find("Taming the sabretooth") != std::string::npos);
}

TEST_CASE("beastmaster: the bear pack's bear runs the sabretooth's graph at 1.4x (the new brown bear); the pack 2's own graph still counts") {
    constexpr const char* kOldBearGraph = "b3a7c2e1-5f4d-4c8b-9e21-7a0d4b6e2f05";  // the bear pack 2.x's own skeleton
    constexpr const char* kSabreGraph = "9c1b120e-4901-495c-9cc0-5de134fbe140";
    BeastRig b;
    CHECK(b.reply(std::string("beastmaster.species ") + kSabreGraph + " 6 1.4") == "bear");
    CHECK(b.reply(std::string("beastmaster.species ") + kSabreGraph + " 6") == "sabretooth");  // the game's: no scale
    CHECK(b.reply(std::string("beastmaster.species ") + kOldBearGraph + " 6 1.4") == "bear");  // an old pack still in
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 1") == "wolf");
    b.beast(60, kSabreGraph, 2, 2, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 60).uniformScale = 1.4f;
    b.look(1, 0, 10.5, 0, 45);
    CHECK(b.reply("beastmaster.tame").find("Taming the bear") != std::string::npos);
    b.seconds(4);
    CHECK(b.reply("beastmaster.list").find("1. Bear - bear, loyalty 1, out") != std::string::npos);
}

TEST_CASE("beastmaster: a creature that gets a dead wild bear's id is not a bear") {
    BeastRig b({{"wild_bear_minutes", "1"}});
    b.spawnable(1);
    b.seconds(61);
    REQUIRE(b.r.fake.spawns.size() == 1);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));  // the wild bear dies; the game gives its id to a wolf
    b.beast(1234, kWolfGraph, 2, 2, kWildBeast, 20, 100);
    b.look(1, 0, 10.5, 0, 45);
    CHECK(b.reply("beastmaster.tame").find("Taming the wolf") != std::string::npos);
}

TEST_CASE("beastmaster: a calmed beast that is out of range for under 2 s (it was fleeing) is still tamed; 2 s breaks it") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    place(b.r.fake, 50, 0, 10, 10);  // it runs on for a moment: 10 m
    b.seconds(1);
    place(b.r.fake, 50, 0, 10, 2);   // and comes to you
    b.seconds(3);
    CHECK(b.noted("You tamed a wolf"));
    CHECK(!b.noted("too far"));
    b.beast(51, kWolfGraph, 0, 4, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    place(b.r.fake, 51, 0, 10, 12);
    b.seconds(3);
    CHECK(b.noted("too far"));
    CHECK(b.faction(51) == kWildBeast);
}

// ---- edge cases ----

TEST_CASE("beastmaster: no XP credit (no killing blow) on bosses, mini-bosses or the player side") {
    BeastRig b;
    wolf_out(b);
    b.beast(62, "00000000-0000-0000-0000-000000000099", 0, 7, 3 /* Vukah */, 20, 100);  // a boss at 20 %
    component<ecs::Boss>(b.r.fake, 62);
    b.beast(63, "00000000-0000-0000-0000-000000000099", 0, 8, 3, 20, 100);  // a mini-boss (its boss bar)
    component<ecs::BossHealthBar>(b.r.fake, 63);
    b.beast(64, "00000000-0000-0000-0000-000000000099", 0, 9, 7 /* Player */, 20, 100);
    b.beast(65, "00000000-0000-0000-0000-000000000099", 0, 10, 8 /* AutomatedPlayer */, 20, 100);
    for (uint32_t target : {62u, 63u, 64u, 65u}) deliver(b.r.fake, "HitEvent", hit_event(1234, target));
    b.seconds(1);
    CHECK(b.r.fake.damages.empty());
}

TEST_CASE("beastmaster: a second tame or feed during a channel turns the first calmed beast wild again") {
    BeastRig b;
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);   // under the crosshair
    b.beast(51, kWolfGraph, 3, -2, kWildBeast, 20, 100);  // beside you
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    CHECK(b.faction(50) == kPlayerAlly);  // calmed
    b.look(1, 0, 10.5, 0, 180);           // you turn: 50 is no longer under the crosshair; 51 is the nearest wild one
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    CHECK(b.faction(51) == kPlayerAlly);
    CHECK(b.faction(50) == kWildBeast);   // not left a stray ally
    CHECK(b.reply("beastmaster.feed").find("You offer the wolf") != std::string::npos);  // 50, wild again and nearest
    CHECK(b.faction(51) == kWildBeast);   // one channel at a time: feeding ends the taming of 51
}

TEST_CASE("beastmaster: a new world drops the old world's taming channel, and the HUD keeps up when the game clock restarts") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.reply("beastmaster.give boar");
    b.spawnable(1);
    CHECK(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(b.hud("out").find("Boar (out)") != std::string::npos);
    b.r.fake.session = 2;  // another world: entity 50 is someone else there, and the clock starts again
    b.r.fake.tick = 0;
    component<ecs::Faction>(b.r.fake, 50).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    fire_load(1);
    b.seconds(4);
    CHECK(b.faction(50) == kWildBeast);  // not tamed, not touched
    CHECK(!b.noted("You tamed"));
    b.reply("beastmaster.dismiss all");
    b.seconds(2);
    CHECK(b.hud("out").find("Boar (out)") == std::string::npos);
}

TEST_CASE("beastmaster: a remembered id that now guards someone else is not ours any more; a body is removed only while dead") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 999;  // another entity's guard now
    b.seconds(2);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);  // not at the first look
    b.seconds(2);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, at home") != std::string::npos);
    b.r.fake.destroyed.clear();
    b.reply("beastmaster.dismiss all");
    CHECK(!contains(b.r.fake.destroyed, 1234));
    // a beast falls; before its body goes, the game gives the id to a living creature
    b.spawnable(1);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1235));
    b.r.fake.attrs[{1235, EMF_ATTR_HEALTH}] = 100;  // alive: another creature
    b.seconds(3);
    CHECK(!contains(b.r.fake.destroyed, 1235));
}

// EMF 0.6.8 move orders: another mod may walk a beast somewhere (it guards a hidden waypoint meanwhile): Beastmaster
// neither takes it for another creature nor sends it back to its owner while it moves.
TEST_CASE("beastmaster: a beast on another mod's move order is left alone (not dropped, not sent back to its owner)") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    b.r.fake.moving[1234] = 7;
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 999;  // the move's waypoint
    const size_t before = b.guards().size();
    b.seconds(5);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
    const auto g = b.guards();
    for (size_t i = before; i < g.size(); ++i) CHECK(g[i].first != 1234u);
    b.r.fake.moving.erase(1234);  // the move ended: it guards its owner again (EMF does that); a stray look starts over
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 1;
    b.seconds(2);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
}

// A beast on a move is not leashed, so a far move can take it out of the world (unloaded); Beastmaster counted it home.
TEST_CASE("beastmaster: a beast that leaves the world on another mod's move stays out and comes back beside its owner") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    b.r.fake.moving[1234] = 7;
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 999;  // the move's waypoint
    b.seconds(2);
    remove_entity(b.r.fake, 1234);  // far away: unloaded; EMF's move ends (gone)
    b.r.fake.moving.erase(1234);
    b.spawnable(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
    b.seconds(1);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(std::abs(b.r.fake.spawns[1].x - 2.0) < 0.01);  // beside its owner at (0, 10, 0)
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
}

// Spirimtin (2026-11-22): "The wolf does not always come back when I glide. Sometimes I need to call it." A beast left
// far behind (a long glide, a fast travel) is unloaded by the game: its creature is gone, and it went home.
TEST_CASE("beastmaster (1.20): a beast whose creature the game removed (left far behind, unloaded) stays out and comes back beside its owner") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    remove_entity(b.r.fake, 1234);  // unloaded far behind its owner, no death
    b.spawnable(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
    b.seconds(1);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(std::abs(b.r.fake.spawns[1].x - 2.0) < 0.01);  // beside its owner at (0, 10, 0)
    CHECK(b.faction(1235) == kPlayerAlly);
}

// Review: the game gives ids out again. A creature that is not ours dying on the old id is no fall of ours, and its body
// (its loot) is left alone.
TEST_CASE("beastmaster (1.20): another creature dying on a gone beast's old id is no fall, and its body is not removed") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    remove_entity(b.r.fake, 1234);  // unloaded behind its owner
    b.spawnable(1);
    b.seconds(1);                   // the check: gone, it stays out
    creature(b, 1234, 5, 5, kWildBeast);  // the id given to a wild beast, which dies at once
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.seconds(2);
    CHECK_FALSE(b.noted("Wolf fell"));
    CHECK_FALSE(contains(b.r.fake.destroyed, 1234));  // its loot stays
    CHECK(b.r.fake.spawns.size() == 2);                // back without a rest
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
}

// Review: on a fast travel the new place loads many creatures at once; one may get the old id before the check looks.
TEST_CASE("beastmaster (1.20): a beast whose id a new creature took before the check (its SpawnTime differs) comes back beside its owner") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);  // its SpawnTime is read
    component<ecs::SpawnTime>(b.r.fake, 1234).spawnTime.value = kSpawnNs + 5000000000LL;  // another creature now
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    b.spawnable(1);
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
    CHECK(b.faction(1234) == kWildBeast);  // the stranger is left as it is
}

TEST_CASE("beastmaster (1.20): a beast the game takes out of the world again and again right after each call stays home") {
    BeastRig b;
    wolf_out(b);
    for (uint32_t id = 1234; id < 1237; ++id) {
        b.seconds(1);
        remove_entity(b.r.fake, id);  // gone each time within seconds of its spawn
        b.spawnable(1);
        b.seconds(1);
    }
    b.seconds(2);
    CHECK(b.noted("Wolf stays home: it cannot stay with you here. Call it again somewhere else."));
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, at home") != std::string::npos);
}

// Spirimtin: "Sometimes when it dies it's not coming back after rest." A death that takes the body at once leaves no
// dead creature for the check to see; the game's death event comes a step or two later.
TEST_CASE("beastmaster (1.20): a beast whose body is gone before the death event arrives still rests and comes back after") {
    BeastRig b({{"rest_s", "10"}});
    wolf_out(b);
    b.seconds(1);
    remove_entity(b.r.fake, 1234);  // died, its body gone at once
    b.spawnable(2);
    b.seconds(1);                   // the check sees no creature: it stays out
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));  // the game's event, late
    b.seconds(1);
    CHECK(b.noted("Wolf fell; it comes back in"));
    CHECK(b.reply("beastmaster.list").find("then comes back") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 1);  // not back before its rest
    b.seconds(10);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(b.noted("Wolf is back"));
}

TEST_CASE("beastmaster: an unknown bait name gives a note and the mod keeps running") {
    BeastRig b({{"bait_wolf", "No_Such_Item"}});
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 100, 100);
    CHECK(b.reply("beastmaster.feed").find("No_Such_Item") != std::string::npos);
    CHECK(b.host->status(b.id) == "running");
    CHECK(b.reply("beastmaster.list").find("no beasts") != std::string::npos);
}

TEST_CASE("wild bears: none near a base (40 m of a flame altar), neither by a player there nor at the spot") {
    BeastRig b({{"wild_bear_minutes", "1"}});
    b.spawnable(2);
    place(b.r.fake, 900, 15, 10, 0);  // a flame altar between the two players
    component<ecs::BaseIdComponent>(b.r.fake, 900);
    add_entity(b.r.fake, 900);
    b.seconds(130);
    CHECK(b.r.fake.spawns.empty());  // both players are at the base
    place(b.r.fake, 1, 0, 10, -300);  // player 1 goes out: a bear may come, but never within 40 m of the altar
    place(b.r.fake, 2, 30, 10, -300);
    b.seconds(61);
    REQUIRE(b.r.fake.spawns.size() == 1);
    const auto s = b.r.fake.spawns[0];
    CHECK(std::hypot(s.x - 15.0, s.z - 0.0) > 40.0);
}

TEST_CASE("beastmaster: a wheel pick calls the beast that was shown, even when the list moved meanwhile (shared and own wheel)") {
    for (const char* shared : {"true", "false"}) {
        BeastRig b({{"shared_wheel", shared}});
        b.reply("beastmaster.give wolf");
        b.reply("beastmaster.give boar");
        b.spawnable(2);
        b.seconds(2);
        press(b, VK_F3);
        REQUIRE(b.r.fake.wheels.size() == 1);
        const auto w = b.r.fake.wheels[0];
        const int boar = index_of(w.items, "Call Boar");
        REQUIRE(boar >= 0);
        CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);  // meanwhile: the list moves up
        b.seconds(11);                                                                 // past the call cooldown
        w.cb(kClient, boar, w.user);
        b.seconds(1);
        REQUIRE_MESSAGE(b.r.fake.spawns.size() == 2, shared);
        CHECK_MESSAGE(guid_text(b.r.fake.spawns[1].guid) == "255fd8d9-4447-445d-8ffc-4d9dc0afdd16", shared);  // the boar
    }
}

// ---- new beasts (the beasts pack): the Aurochs ----
namespace {
constexpr const char* kBoarGraph = "aed0ecec-8a98-4fd3-a450-ab4c508b0ad4";
}  // namespace

TEST_CASE("beastmaster: an aurochs is the boar graph at 1.2x or more (WildBeast); a game boar or a scaled hound pet is not") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    CHECK(b.reply(std::string("beastmaster.species ") + kBoarGraph + " 6 1.3") == "aurochs");
    CHECK(b.reply(std::string("beastmaster.species ") + kBoarGraph + " 6") == "boar");
    CHECK(b.reply(std::string("beastmaster.species ") + kBoarGraph + " 3 1.3") == "unknown");  // a Vukah's big boar
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 4 1.25") == "hound");     // the scavengers' pet
    b.beast(50, kBoarGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 50).uniformScale = 1.3f;
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming the aurochs") != std::string::npos);
    b.seconds(4);
    CHECK(b.reply("beastmaster.list").find("1. Aurochs - aurochs, loyalty 1, out") != std::string::npos);
    // called: the pack's template, with 3x health
    b.reply("beastmaster.dismiss all");
    b.spawnable(1);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Aurochs").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kAurochsTemplate);
    auto& h = component<ecs::Health>(b.r.fake, 1234);
    h.dataStorage[2] = 40;
    b.seconds(1);
    CHECK(h.dataStorage[3] == 40);  // 40 + 40 = 80 = 2 x 40: a tamed aurochs' role (a wild one has 3x)
}

TEST_CASE("beastmaster: a beast whose pack is missing goes home with one note; it is not called again every second") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa aurochs 0 1 Aurochs\n");  // saved as out
    b.r.fake.session = 2;
    b.r.fake.spawn_fails = true;  // this game has no aurochs (the beasts pack is not installed)
    fire_load(1);
    b.seconds(5);
    size_t notes = 0;
    for (const auto& n : b.r.fake.notes) notes += n.find("Aurochs") != std::string::npos;
    CHECK(notes == 1);
    CHECK(b.reply("beastmaster.list").find("Aurochs - aurochs, loyalty 1, at home") != std::string::npos);
    CHECK(b.reply("beastmaster.call Aurochs").find("pack") != std::string::npos);
}

TEST_CASE("beastmaster: a pack beast that cannot come says it comes with Beastmaster's creature packs and how to install them") {
    BeastRig b;
    b.reply("beastmaster.give bear");
    b.r.fake.spawn_fails = true;  // no bear in this game: no pack, or its content was not built
    const std::string call = b.reply("beastmaster.call Bear");
    CHECK(call.find("Beastmaster's creature packs (in its download)") != std::string::npos);
    CHECK(call.find("Install Beastmaster's download with Kiln, leave its creature packs switched on") != std::string::npos);
    CHECK(call.find("EMF.exe") == std::string::npos);  // Kiln installs them (1.22.1)
    CHECK(call.find("need EML") == std::string::npos);  // EMF builds the packs itself (0.4.0)
    CHECK(call.find("Install EML") == std::string::npos);
    CHECK(call.find("emf_beastmaster") == std::string::npos);  // no folder names
    write(b.data, "b 0x00000000000000aa bear 0 1 Bear\n");  // saved as out
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(5);
    std::string note;
    for (const auto& n : b.r.fake.notes)
        if (n.find("Bear") != std::string::npos) note = n;
    CHECK(note.find("stays home") != std::string::npos);
    CHECK(note.find("Beastmaster's creature packs") != std::string::npos);
    CHECK(note.find("EML") == std::string::npos);
}

TEST_CASE("wild beasts: with only the beasts pack installed, wild aurochs and snakes come (the missing bear is skipped)") {
    BeastRig b({{"wild_bear_minutes", "1"}});
    b.r.fake.missing_templates.insert(guid_bytes(kBearTemplate));
    no_rare_snakes(b.r.fake);
    b.spawnable(8);
    for (int round = 0; round < 4; ++round) {
        const size_t before = b.r.fake.spawns.size();
        b.seconds(61);
        REQUIRE(b.r.fake.spawns.size() == before + 1);
        const std::string spawned = guid_text(b.r.fake.spawns.back().guid);
        const bool aurochs = spawned == kAurochsTemplate;
        CHECK((aurochs || spawned == "d4c87337-8c53-41df-8488-8079046e1502"));  // the pack's aurochs or snake
        const uint32_t id = 1234 + static_cast<uint32_t>(before);
        component<ecs::ScaleComponent>(b.r.fake, id).uniformScale = aurochs ? 1.3f : 1.0f;  // the pack's sizes
        CHECK(b.faction(id) == kWildBeast);
        b.seconds(60);
        CHECK(b.r.fake.spawns.size() == before + 1);  // one at a time: it is still about
        b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 0;     // killed
    }
    CHECK(logged(b.r.fake, "wild bears") <= 1);
}

// ---- the beasts pack's snake: a skeleton of its own, played by its own copy of the wolf's graph ----
namespace {
constexpr const char* kSnakeGraph = "d4c87337-8c53-41df-8488-8079046e1505";
constexpr const char* kSnakeTemplate = "d4c87337-8c53-41df-8488-8079046e1502";
}  // namespace

TEST_CASE("beastmaster: a snake is its own graph (WildBeast): tamed, listed, called with the pack's template and its role's health") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    CHECK(b.reply(std::string("beastmaster.species ") + kSnakeGraph + " 6 1") == "snake");
    CHECK(b.reply(std::string("beastmaster.species ") + kSnakeGraph + " 6") == "snake");
    b.beast(50, kSnakeGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 50).uniformScale = 1.0f;
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming the snake") != std::string::npos);
    b.seconds(4);
    CHECK(b.reply("beastmaster.list").find("1. Snake - snake, loyalty 1, out") != std::string::npos);
    b.reply("beastmaster.dismiss all");
    b.spawnable(1);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Snake").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kSnakeTemplate);
    auto& h = component<ecs::Health>(b.r.fake, 1234);
    h.dataStorage[2] = 40;
    b.seconds(1);
    CHECK(h.dataStorage[3] == 8);  // 40 x 0.2: a tamed snake's role, 1.2x (a wild one has 2x)
    CHECK(b.reply("beastmaster.give snake").find("snake") != std::string::npos);
}

TEST_CASE("wild beasts: wild snakes come with the beasts pack, one at a time") {
    BeastRig b({{"wild_bear_minutes", "1"}});
    b.r.fake.missing_templates.insert(guid_bytes(kBearTemplate));
    b.r.fake.missing_templates.insert(guid_bytes(kAurochsTemplate));
    no_rare_snakes(b.r.fake);
    b.spawnable(8);
    for (int round = 0; round < 3; ++round) {
        const size_t before = b.r.fake.spawns.size();
        b.seconds(61);
        REQUIRE(b.r.fake.spawns.size() == before + 1);
        CHECK(guid_text(b.r.fake.spawns.back().guid) == kSnakeTemplate);
        const uint32_t id = 1234 + static_cast<uint32_t>(before);
        component<ecs::ScaleComponent>(b.r.fake, id).uniformScale = 1.0f;  // the pack's snake
        CHECK(b.faction(id) == kWildBeast);
        b.seconds(60);
        CHECK(b.r.fake.spawns.size() == before + 1);  // one at a time: it is still about
        b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 0;     // killed
    }
}

// ---- the beasts pack's rare snakes: crimson, golden king and albino, each its own copy of the snake's graph ----
namespace {
constexpr const char* kCrimsonGraph = "d4c87337-8c53-41df-8488-8079046e1515";
constexpr const char* kCrimsonTemplate = "d4c87337-8c53-41df-8488-8079046e1512";
constexpr const char* kGoldenGraph = "d4c87337-8c53-41df-8488-8079046e1525";
constexpr const char* kGoldenTemplate = "d4c87337-8c53-41df-8488-8079046e1522";
constexpr const char* kAlbinoGraph = "d4c87337-8c53-41df-8488-8079046e1535";
constexpr const char* kAlbinoTemplate = "d4c87337-8c53-41df-8488-8079046e1532";
constexpr uint32_t kRune = 0x5e000001, kRareRune = 0x5e000002, kEpicSword = 0x5e000003;

// Beastmaster with every math.random answer fixed by `beastmaster.test_roll <r>`: math.random() is r, math.random(m, n)
// is m below 0.5 and n from 0.5 (math.random(n) as math.random(1, n)).
struct RollRig : BeastRig {
    explicit RollRig(const std::map<std::string, std::string>& settings = {}) : BeastRig(settings) {
        r.fake.item_names[kRune] = "Material_T1_Token_WeaponUpgrade_Rune01";
        r.fake.item_names[kRareRune] = "Material_T2_Token_WeaponUpgrade_Rune02";
        r.fake.item_names[kEpicSword] = "Weapon_T1_1H_SwordEpic_01";
        edit_main("local wild_mod = require(\"wild\")\n",
                  "TEST_ROLL = 0.5\n"
                  "math.random = function(m, n)\n"
                  "  if m == nil then return TEST_ROLL end\n"
                  "  if n == nil then m, n = 1, m end\n"
                  "  if TEST_ROLL < 0.5 then return m end\n"
                  "  return n\n"
                  "end\n"
                  "emf.command(\"test_roll\", \"<r>\", function(w, a) TEST_ROLL = tonumber(a[1]) end)\n");
    }
    void roll(double v) { reply("beastmaster.test_roll " + std::to_string(v)); }
    // The puts made into `entity`'s inventory: item -> (count, level, rarity or -1)
    std::map<uint32_t, std::tuple<uint32_t, uint32_t, int>> puts_to(uint32_t entity) {
        std::map<uint32_t, std::tuple<uint32_t, uint32_t, int>> out;
        for (const auto& p : r.fake.puts)
            if (p.entity == entity)
                out[p.item] = {p.count, p.level, (p.flags & EMF_ITEMS_RARITY) ? static_cast<int>(p.rarity) : -1};
        return out;
    }
};
}  // namespace

TEST_CASE("beastmaster: the rare snakes are their own graphs: tamed, called with their role's health, fed their baits") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    CHECK(b.reply(std::string("beastmaster.species ") + kCrimsonGraph + " 6 1.15") == "crimson_snake");
    CHECK(b.reply(std::string("beastmaster.species ") + kGoldenGraph + " 6 1.25") == "golden_snake");
    CHECK(b.reply(std::string("beastmaster.species ") + kAlbinoGraph + " 6 1.35") == "albino_snake");
    CHECK(b.r.fake.settings["beastmaster.bait_crimson_snake"] == "Food_T2_raw_bad_meat_Game");
    CHECK(b.r.fake.settings["beastmaster.bait_golden_snake"] == "Food_T3_Turkey_Bait");
    CHECK(b.r.fake.settings["beastmaster.bait_albino_snake"] == "Food_T5_Yak_Bait");
    b.beast(50, kAlbinoGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 50).uniformScale = 1.35f;
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming the albino snake") != std::string::npos);
    b.seconds(4);
    CHECK(b.noted("You tamed an albino snake: Albino snake"));
    CHECK(b.reply("beastmaster.list").find("1. Albino snake - albino snake, loyalty 1, out") != std::string::npos);
    b.reply("beastmaster.dismiss all");
    b.spawnable(1);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call 1").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kAlbinoTemplate);
    auto& h = component<ecs::Health>(b.r.fake, 1234);
    h.dataStorage[2] = 40;
    b.seconds(1);
    CHECK(h.dataStorage[3] == 8);  // 40 x 0.2: a tamed albino snake's role, 1.2x (a wild one has 5x)
    CHECK(says(b.reply("beastmaster.give crimson_snake"), "added Crimson snake (crimson snake)"));
    CHECK(says(b.reply("beastmaster.give golden_snake"), "added Golden king snake (golden king snake)"));
}

TEST_CASE("wild beasts: a wild snake is now and then a rare one: albino 0.25 %, golden king 0.4 %, crimson 1 % of them") {
    RollRig b({{"wild_bear_minutes", "1"}});
    b.r.fake.missing_templates.insert(guid_bytes(kBearTemplate));
    b.r.fake.missing_templates.insert(guid_bytes(kAurochsTemplate));
    b.spawnable(8);
    // the roll in [0, 1): albino under 0.0025, golden king under 0.0065, crimson under 0.0165, else a snake
    const std::vector<std::pair<double, const char*>> rounds = {
        {0.001, kAlbinoTemplate}, {0.005, kGoldenTemplate}, {0.012, kCrimsonTemplate}, {0.02, kSnakeTemplate},
        {0.3, kSnakeTemplate}};
    for (const auto& [roll, want] : rounds) {
        CAPTURE(roll);
        b.roll(roll);
        const size_t before = b.r.fake.spawns.size();
        b.seconds(61);
        REQUIRE(b.r.fake.spawns.size() == before + 1);
        CHECK(guid_text(b.r.fake.spawns.back().guid) == want);
        const uint32_t id = 1234 + static_cast<uint32_t>(before);
        component<ecs::ScaleComponent>(b.r.fake, id).uniformScale = 1.0f;
        b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 0;  // killed: the next one may come
    }

    // a rare snake the game does not have (an older beasts pack) comes as a snake, with one log line
    RollRig old({{"wild_bear_minutes", "1"}});
    for (const char* t : {kBearTemplate, kAurochsTemplate, kCrimsonTemplate}) old.r.fake.missing_templates.insert(guid_bytes(t));
    old.spawnable(4);
    old.roll(0.012);
    old.seconds(61);
    REQUIRE(old.r.fake.spawns.size() == 1);
    CHECK(guid_text(old.r.fake.spawns[0].guid) == kSnakeTemplate);
    CHECK(logged(old.r.fake, "wild crimson snakes") == 1);
}

TEST_CASE("wild beasts: the wilds pack's animals never come as rare wild beasts (they come in place of the game's)") {
    RollRig b({{"wild_bear_minutes", "1"}});
    for (const char* t : {kBearTemplate, kAurochsTemplate, kSnakeTemplate, kCrimsonTemplate, kGoldenTemplate,
                          kAlbinoTemplate})
        b.r.fake.missing_templates.insert(guid_bytes(t));
    b.spawnable(4);
    b.seconds(61);
    CHECK(b.r.fake.spawns.empty());  // the fox, the bears, the panthers... are not among them
}

TEST_CASE("wild beasts: a wild albino snake keeps 5x the game's base health") {
    RollRig b({{"wild_bear_minutes", "1"}});
    b.r.fake.missing_templates.insert(guid_bytes(kBearTemplate));
    b.r.fake.missing_templates.insert(guid_bytes(kAurochsTemplate));
    b.spawnable(1);
    b.roll(0.001);
    b.seconds(61);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kAlbinoTemplate);
    auto& h = component<ecs::Health>(b.r.fake, 1234);
    h.dataStorage[2] = 30;
    b.seconds(1);
    CHECK(h.dataStorage[3] == 120);  // 30 + 120 = 150 = 5 x 30
}

TEST_CASE("rare snakes: the slayer gets runes, maybe the tier-2 rune and gear at their level; nobody far away does") {
    RollRig b;
    // an albino, lucky rolls: the fewest runes (6), the tier-2 rune (50 %) and legendary gear (25 %)
    b.roll(0.001);
    b.beast(70, kAlbinoGraph, 0, 5, kWildBeast, 0, 100);
    component<ecs::ScaleComponent>(b.r.fake, 70).uniformScale = 1.35f;
    deliver(b.r.fake, "HitEvent", hit_event(1, 70));
    deliver(b.r.fake, "EntityDiedEvent", died_event(70));
    b.seconds(1);
    auto got = b.puts_to(1);
    REQUIRE(got.count(kRune) == 1);
    CHECK(std::get<0>(got[kRune]) == 6);
    REQUIRE(got.count(kRareRune) == 1);
    CHECK(std::get<0>(got[kRareRune]) == 1);
    REQUIRE(got.count(kEpicSword) == 1);
    CHECK(std::get<0>(got[kEpicSword]) == 1);
    CHECK(std::get<1>(got[kEpicSword]) == 10);  // the slayer's level
    CHECK(std::get<2>(got[kEpicSword]) == 4);   // legendary
    CHECK(b.puts_to(2).empty());

    // a crimson, unlucky rolls: the most runes (5), nothing else; player 2 hit it last
    b.r.fake.puts.clear();
    b.roll(0.99);
    b.beast(71, kCrimsonGraph, 30, 5, kWildBeast, 0, 100);
    deliver(b.r.fake, "HitEvent", hit_event(1, 71));
    deliver(b.r.fake, "HitEvent", hit_event(2, 71));
    deliver(b.r.fake, "EntityDiedEvent", died_event(71));
    b.seconds(1);
    got = b.puts_to(2);
    REQUIRE(got.size() == 1);
    CHECK(std::get<0>(got[kRune]) == 5);
    CHECK(b.puts_to(1).empty());

    // a golden king with lucky rolls: epic gear (10 %), runes 4
    b.r.fake.puts.clear();
    b.roll(0.001);
    b.beast(72, kGoldenGraph, 0, 5, kWildBeast, 0, 100);
    deliver(b.r.fake, "HitEvent", hit_event(1, 72));
    deliver(b.r.fake, "EntityDiedEvent", died_event(72));
    b.seconds(1);
    got = b.puts_to(1);
    CHECK(std::get<0>(got[kRune]) == 4);
    CHECK(std::get<2>(got[kEpicSword]) == 3);  // epic

    // no player's hit (a beast or a fall killed it): the nearest player within 60 m
    b.r.fake.puts.clear();
    b.beast(73, kCrimsonGraph, 28, 0, kWildBeast, 0, 100);
    deliver(b.r.fake, "EntityDiedEvent", died_event(73));
    b.seconds(1);
    CHECK(b.puts_to(2).count(kRune) == 1);
    CHECK(b.puts_to(1).empty());

    // far from every player and no player's hit: no bonus; nor for a tamed one, a plain snake, or a wolf
    b.r.fake.puts.clear();
    b.beast(74, kCrimsonGraph, 200, 200, kWildBeast, 0, 100);
    deliver(b.r.fake, "EntityDiedEvent", died_event(74));
    b.beast(75, kCrimsonGraph, 0, 5, kPlayerAlly, 0, 100);
    deliver(b.r.fake, "HitEvent", hit_event(1, 75));
    deliver(b.r.fake, "EntityDiedEvent", died_event(75));
    b.beast(76, kSnakeGraph, 0, 5, kWildBeast, 0, 100);
    deliver(b.r.fake, "HitEvent", hit_event(1, 76));
    deliver(b.r.fake, "EntityDiedEvent", died_event(76));
    b.beast(77, kWolfGraph, 0, 5, kWildBeast, 0, 100);
    deliver(b.r.fake, "HitEvent", hit_event(1, 77));
    deliver(b.r.fake, "EntityDiedEvent", died_event(77));
    b.seconds(1);
    CHECK(b.r.fake.puts.empty());
}

// ---- the sabretooth graph: no pack beast on it ----
namespace {
constexpr const char* kSabretoothGraph = "9c1b120e-4901-495c-9cc0-5de134fbe140";
}

TEST_CASE("beastmaster: no panther: a small sabretooth is a sabretooth, give panther is refused") {
    BeastRig b;
    // Beastmaster 1.1's panther was 0.85, which is the wilds lion's size now: a sabretooth-graph creature at a size no
    // wilds animal has is a sabretooth
    CHECK(b.reply(std::string("beastmaster.species ") + kSabretoothGraph + " 6 0.75") == "sabretooth");
    CHECK(b.reply("beastmaster.give panther").find("no species panther") != std::string::npos);
    CHECK(b.reply("beastmaster.give panther").find("aurochs") != std::string::npos);  // the list names every species
}

TEST_CASE("beastmaster: a panther saved by Beastmaster 1.1 loads as a sabretooth (it keeps its name and slot)") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa panther 0 0 Shadow\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("Shadow - sabretooth") != std::string::npos);
    CHECK(list.find("panther") == std::string::npos);
}

TEST_CASE("beastmaster: an aurochs that was out comes back after its first call-backs fail for a moment (no position yet, one refused spawn)") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa aurochs 0 1 Aurochs\n");
    b.r.fake.session = 2;
    b.r.fake.components.erase(std::make_pair(ecs::CurrentTransform::kHash, 1u));  // the player is not placed yet
    fire_load(1);
    b.seconds(2);
    place(b.r.fake, 1, 0, 10, 0);
    b.r.fake.spawn_fails = true;  // then the game refuses one spawn
    b.seconds(1);
    b.r.fake.spawn_fails = false;
    b.spawnable(1);
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kAurochsTemplate);
    CHECK(b.reply("beastmaster.list").find("Aurochs - aurochs, loyalty 1, out") != std::string::npos);
    size_t notes = 0;
    for (const auto& x : b.r.fake.notes) notes += x.find("Aurochs") != std::string::npos;
    CHECK(notes == 0);
}

// ---- holding a beast during the taming channel (a beaten beast that flees runs out of range) ----
namespace {
// Movement's attribute storage: [0] movement, [1] the multiplier (1 normally), [2..] speeds
float move_mul(Fake& f, uint32_t id) {  // read as it is (component<> would reset it)
    const auto& v = f.components[{ecs::Movement::kHash, id}];
    return v.size() < sizeof(ecs::Movement) ? -1.0f : reinterpret_cast<const ecs::Movement*>(v.data())->dataStorage[1];
}
void set_move_mul(Fake& f, uint32_t id, float m) { component<ecs::Movement>(f, id).dataStorage[1] = m; }
}  // namespace

TEST_CASE("beastmaster: a beast being tamed is held: its movement multiplier is 0 for the channel and back after") {
    BeastRig b;
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    set_move_mul(b.r.fake, 50, 1.0f);
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    CHECK(move_mul(b.r.fake, 50) == 0.0f);
    b.seconds(4);
    CHECK(b.noted("You tamed a wolf"));
    CHECK(move_mul(b.r.fake, 50) == 1.0f);
}

TEST_CASE("beastmaster: a held beast is let go when the channel breaks or another one starts") {
    BeastRig b;
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    set_move_mul(b.r.fake, 50, 1.0f);
    b.look(1, 0, 10.5, 0, 0);
    b.reply("beastmaster.tame");
    CHECK(move_mul(b.r.fake, 50) == 0.0f);
    // another beaten wolf under the crosshair, the first one aside: a new channel lets the first go
    place(b.r.fake, 50, 6, 10, 3);
    b.beast(51, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    set_move_mul(b.r.fake, 51, 1.0f);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    CHECK(move_mul(b.r.fake, 50) == 1.0f);
    CHECK(move_mul(b.r.fake, 51) == 0.0f);
    // the player walks far away: the held beast stays where it is (it is not dragged along), the channel breaks and
    // the beast is let go
    place(b.r.fake, 1, 0, 10, -40);
    b.seconds(4);
    CHECK(teleports_of(b.r.fake, 51) == 0);
    CHECK(b.noted("too far"));
    CHECK(move_mul(b.r.fake, 51) == 1.0f);
}

TEST_CASE("beastmaster: a slow or a fast ground's effect that starts or ends during the taming is as it should be after it") {
    for (const float amount : {0.5f, -0.5f}) {
        CAPTURE(amount);
        BeastRig b;
        b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
        set_move_mul(b.r.fake, 50, 1.0f + amount);  // it stands on such ground, or is slowed by a hit
        b.look(1, 0, 10.5, 0, 0);
        REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
        CHECK(move_mul(b.r.fake, 50) == 0.0f);
        b.seconds(1);
        set_move_mul(b.r.fake, 50, move_mul(b.r.fake, 50) - amount);  // over: the game takes its amount off
        b.seconds(1);
        CHECK(move_mul(b.r.fake, 50) == doctest::Approx(0.0));  // still held
        b.seconds(3);
        CHECK(b.noted("You tamed a wolf"));
        CHECK(move_mul(b.r.fake, 50) == doctest::Approx(1.0));
    }
}

TEST_CASE("beastmaster: a beast that still runs off during the taming is put back where it was held, and tamed") {
    BeastRig b;
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    b.look(1, 0, 10.5, 0, 0);
    b.reply("beastmaster.tame");
    place(b.r.fake, 50, 0, 10, 12);  // it runs off
    b.seconds(1);
    REQUIRE(teleports_of(b.r.fake, 50) == 1);  // once in that second, not every step
    const auto t = b.r.fake.teleports.back();
    CHECK(std::hypot(t.x - 0.0, t.z - 5.0) <= 0.5);  // where it was when the taming began (0, 10, 5)
    CHECK((t.flags & EMF_TELEPORT_FIND_GROUND) != 0);
    place(b.r.fake, 50, t.x, 10, t.z);  // the game moved it
    b.seconds(4);
    CHECK(b.noted("You tamed a wolf"));
    CHECK(!b.noted("too far"));
    CHECK(teleports_of(b.r.fake, 50) == 1);
}

TEST_CASE("beastmaster: feeding holds the beast too, and lets it go when the feeding ends") {
    BeastRig b;
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 100, 100);
    set_move_mul(b.r.fake, 50, 1.0f);
    b.look(1, 0, 10.5, 0, 0);
    b.reply("beastmaster.feed");
    CHECK(move_mul(b.r.fake, 50) == 0.0f);
    b.seconds(11);  // no more bait: it loses interest
    CHECK(b.noted("lost interest"));
    CHECK(move_mul(b.r.fake, 50) == 1.0f);
}

TEST_CASE("beastmaster: a feed with an unknown bait name leaves the beast free to move") {
    BeastRig b({{"bait_wolf", "No_Such_Item"}});
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 100, 100);
    set_move_mul(b.r.fake, 50, 1.0f);
    CHECK(b.reply("beastmaster.feed").find("No_Such_Item") != std::string::npos);
    CHECK(move_mul(b.r.fake, 50) == 1.0f);
}

TEST_CASE("beastmaster: a beast in one player's taming cannot be fed or tamed by another, and is let go once") {
    BeastRig b;
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    set_move_mul(b.r.fake, 50, 1.0f);
    b.look(1, 0, 10.5, 0, 0);
    b.reply("beastmaster.feed");  // player 1 holds it (feeding)
    CHECK(move_mul(b.r.fake, 50) == 0.0f);
    place(b.r.fake, 2, 0, 10, 9);  // player 2 right behind it, looking at it
    b.look(2, 0, 10.5, 9, 180);
    CHECK(b.reply("beastmaster.feed", 2, 0xBB).find("Someone else") != std::string::npos);
    CHECK(b.reply("beastmaster.tame", 2, 0xBB).find("Someone else") != std::string::npos);
    b.seconds(11);  // player 1's feeding ends: the wolf moves again, and nothing sets it back to 0
    CHECK(b.noted("lost interest"));
    CHECK(move_mul(b.r.fake, 50) == 1.0f);
    b.seconds(11);
    CHECK(move_mul(b.r.fake, 50) == 1.0f);
}

// ---- stepping aside: the game keeps a no-build zone around every creature with the enemy AI (add_no_buildzones_enemy),
// so a beast at your side blocks building and placing there ----
namespace {
// Player `p` holds something to build or place (the game's building cursor has an item), or not.
void building(Fake& f, uint32_t p, bool on) {
    component<ecs::ServerCursor>(f, p).currentBuildingItemInstance.itemId.value = on ? 0x1234u : 0u;
}
size_t mana_paid(const Fake& f, uint32_t p, int32_t cost) {
    size_t n = 0;
    for (const auto& [e, a, d] : f.attr_adds) n += e == p && a == EMF_ATTR_MANA && d == -cost;
    return n;
}
size_t notes_with(const Fake& f, const std::string& needle) {
    size_t n = 0;
    for (const auto& x : f.notes) n += x.find(needle) != std::string::npos;
    return n;
}
}  // namespace

TEST_CASE("beastmaster: beasts step aside while their owner builds and come back after, free; a call meanwhile waits") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.spawnable(4);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 1);
    building(b.r.fake, 1, true);
    b.seconds(2);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) != b.r.fake.destroyed.end());
    CHECK(notes_with(b.r.fake, "step aside while you build") == 1);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, aside") != std::string::npos);  // still out: it comes back
    CHECK(b.hud("out").find("Wolf (aside, building)") != std::string::npos);
    b.seconds(11);
    CHECK(b.r.fake.spawns.size() == 1);  // not while building
    CHECK(b.reply("beastmaster.call Boar").find("while you build") != std::string::npos);
    building(b.r.fake, 1, false);
    b.seconds(1);
    CHECK(b.r.fake.spawns.size() == 1);  // a moment after (the hammer goes back and forth)
    b.seconds(4);
    REQUIRE(b.r.fake.spawns.size() == 2);  // the wolf is back beside its owner
    CHECK(guid_text(b.r.fake.spawns[1].guid) == kWolfTemplate);
    CHECK(std::abs(b.r.fake.spawns[1].x - 2.0) <= 1.0);
    CHECK(mana_paid(b.r.fake, 1, 15) == 1);  // free: only the first call cost mana
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
    // a second time: no second note; with make_room off they stay
    building(b.r.fake, 1, true);
    b.seconds(2);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1235u) != b.r.fake.destroyed.end());
    CHECK(notes_with(b.r.fake, "step aside while you build") == 1);
    b.r.fake.settings["beastmaster.make_room"] = "false";
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 3);
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 3);  // and stay
}

// ---- in the air: a beast far from its owner is brought beside them with the game's ground search (10 m at most), so
// beside an owner on the glider it stood in the air and fell to its death (a player's report) ----
namespace {
// Player `p`'s movement as the game's DynamicLocomotion.state: 0 on the ground, 2 falling, 4 on the glider.
void moving_as(Fake& f, uint32_t p, int state) {
    component<ecs::DynamicLocomotion>(f, p).state = static_cast<emf::gen::ecs::LocomotionState>(state);
}
}  // namespace

TEST_CASE("beastmaster: beasts step aside while their owner glides and come back beside them a moment after landing, free") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.spawnable(4);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 1);
    moving_as(b.r.fake, 1, 4);  // the glider out, 50 m up
    place(b.r.fake, 1, 0, 60, 0);
    b.seconds(2);  // half a second in the glider's state
    CHECK(contains(b.r.fake.destroyed, 1234));
    CHECK(notes_with(b.r.fake, "step aside while you are in the air") == 1);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, aside") != std::string::npos);  // still out
    CHECK(b.hud("out").find("Wolf (aside, in the air)") != std::string::npos);
    CHECK(b.reply("beastmaster.call Boar").find("once you land") != std::string::npos);
    for (int i = 1; i <= 10; ++i) {  // a long glide, 8 m a second
        place(b.r.fake, 1, 8.0 * i, 60.0 - i, 0);
        b.seconds(1);
    }
    CHECK(b.r.fake.spawns.size() == 1);  // not while in the air
    CHECK(teleports_of(b.r.fake, 1234) == 0);
    moving_as(b.r.fake, 1, 0);  // landed
    place(b.r.fake, 1, 90, 10, 0);
    b.seconds(1);
    CHECK(b.r.fake.spawns.size() == 1);  // a moment after
    b.seconds(1);
    REQUIRE(b.r.fake.spawns.size() == 2);  // the wolf is back beside its owner, where they landed
    CHECK(guid_text(b.r.fake.spawns[1].guid) == kWolfTemplate);
    CHECK(std::abs(b.r.fake.spawns[1].x - 92.0) <= 1.0);
    CHECK(std::abs(b.r.fake.spawns[1].y - 10.5) <= 1.0);
    CHECK(mana_paid(b.r.fake, 1, 15) == 1);  // free: only the first call cost mana
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
    // a second glide: no second note
    moving_as(b.r.fake, 1, 4);
    place(b.r.fake, 1, 100, 40, 0);
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1235));
    CHECK(notes_with(b.r.fake, "step aside while you are in the air") == 1);
}

TEST_CASE("beastmaster: a jump keeps the beasts out, a fall of 1.5 s sends them aside; an air state while standing still does not") {
    BeastRig b;
    wolf_out(b);
    b.spawnable(1);
    b.seconds(1);
    moving_as(b.r.fake, 1, 2);  // a jump: falling for a moment
    place(b.r.fake, 1, 0, 11, 1);
    b.seconds(1);
    moving_as(b.r.fake, 1, 0);
    place(b.r.fake, 1, 0, 10, 2);
    b.seconds(3);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    // the glider's state, but the owner does not move (a state the game left over, not a glide): they stay
    moving_as(b.r.fake, 1, 4);
    b.seconds(4);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    // a long fall: aside once it lasted 1.5 s
    moving_as(b.r.fake, 1, 2);
    place(b.r.fake, 1, 0, 40, 2);
    b.seconds(1);
    place(b.r.fake, 1, 0, 35, 2);
    b.seconds(1);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    place(b.r.fake, 1, 0, 25, 2);
    b.seconds(1);
    CHECK(contains(b.r.fake.destroyed, 1234));
    // another player's glide does not send them aside
    moving_as(b.r.fake, 1, 0);
    place(b.r.fake, 1, 0, 10, 2);
    b.seconds(3);
    REQUIRE(b.r.fake.spawns.size() == 2);
    moving_as(b.r.fake, 2, 4);
    place(b.r.fake, 2, 30, 50, 0);
    b.seconds(2);
    CHECK(!contains(b.r.fake.destroyed, 1235));
}

TEST_CASE("beastmaster: beastmaster.air prints each player's movement state and whether they count as in the air") {
    BeastRig b;
    b.seconds(1);  // seen on the ground first
    moving_as(b.r.fake, 1, 4);
    place(b.r.fake, 1, 0, 60, 0);
    b.seconds(2);
    const std::string text = b.reply("beastmaster.air");
    CHECK(text.find("player 1: movement state 4") != std::string::npos);
    CHECK(text.find("height 60.0, in the air true") != std::string::npos);
    CHECK(text.find("player 2: movement state nil") != std::string::npos);  // no DynamicLocomotion
}

TEST_CASE("beastmaster: an air state while walking on flat ground (a state the game left over) keeps the beasts out; a fall must drop 6 m") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    moving_as(b.r.fake, 1, 2);  // falling, but walking on flat ground 2 m a second
    for (int i = 1; i <= 4; ++i) {
        place(b.r.fake, 1, 2.0 * i, 10, 0);
        place(b.r.fake, 1234, 2.0 * i + 2, 10, 0);
        b.seconds(1);
    }
    CHECK(!contains(b.r.fake.destroyed, 1234));
    moving_as(b.r.fake, 1, 4);  // the glider's state, walking on flat ground
    for (int i = 5; i <= 8; ++i) {
        place(b.r.fake, 1, 2.0 * i, 10, 0);
        place(b.r.fake, 1234, 2.0 * i + 2, 10, 0);
        b.seconds(1);
    }
    CHECK(!contains(b.r.fake.destroyed, 1234));
    moving_as(b.r.fake, 1, 2);  // a slow slide down a slope: 2 m in 2 s is no fall
    place(b.r.fake, 1, 20, 9, 0);
    b.seconds(1);
    place(b.r.fake, 1, 22, 8, 0);
    b.seconds(1);
    place(b.r.fake, 1, 24, 7, 0);
    b.seconds(1);
    CHECK(!contains(b.r.fake.destroyed, 1234));
}

// ---- short moments (1.23): a player's report from a dedicated server, beasts stepped aside now and then in a fight and
// on a road, with no building, jump or glide ----
TEST_CASE("beastmaster (1.23): a building item held for a moment (the hotbar scrolled past it) does not send the beasts aside; 1 s does") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    building(b.r.fake, 1, true);
    b.seconds(1);
    building(b.r.fake, 1, false);
    b.seconds(4);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    building(b.r.fake, 1, true);
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));
}

// Players' reports (1.25): beasts stepped aside "building" while their owner used a bow or a staff. Seen in the game: an
// aimed staff's spell is in both cursors, an aimed bow's arrow only in NetworkCursor.
TEST_CASE("beastmaster (1.37.2): aiming a bow or a staff, or a rod's bait, is not building; a block in hand still is") {
    BeastRig b;
    b.r.fake.item_names[0x2001] = "Ammo_T1_Arrow_Scrap_lvl10";
    b.r.fake.item_names[0x2002] = "Ammo_T1_Spell_Fire_Ball_lvl10";
    b.r.fake.item_names[0x2003] = "Material_T0_simple_FishingBait";
    b.r.fake.item_names[0x2004] = "_Ammo_Consumable_Fireworks_01_Purple_Projectile";
    b.r.fake.item_names[0x2005] = "Block_T4_Stone_HighlyPolished_REWARD";
    wolf_out(b);
    b.seconds(1);
    auto& server = component<ecs::ServerCursor>(b.r.fake, 1).currentBuildingItemInstance.itemId.value;
    auto& network = component<ecs::NetworkCursor>(b.r.fake, 1).currentBuildingItemId.value;
    network = 0x2001;  // the bow: only the copy has the arrow
    b.seconds(5);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    for (uint32_t ammo : {0x2002u, 0x2003u, 0x2004u}) {
        CAPTURE(ammo);
        server = network = ammo;
        b.seconds(5);
        CHECK(!contains(b.r.fake.destroyed, 1234));
    }
    server = network = 0x2005;
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("beastmaster (1.23): a glider state for a moment (one step) does not send the beasts aside; half a second does") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    moving_as(b.r.fake, 1, 4);
    place(b.r.fake, 1, 0, 12, 2);
    b.seconds(1);
    moving_as(b.r.fake, 1, 0);
    place(b.r.fake, 1, 0, 10, 4);
    b.seconds(3);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    moving_as(b.r.fake, 1, 3);  // Flying, the same
    place(b.r.fake, 1, 0, 12, 6);
    b.seconds(1);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    place(b.r.fake, 1, 0, 14, 8);
    b.seconds(1);
    CHECK(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("beastmaster (1.23): another player builds near only within 10 m of the owner or a beast") {
    BeastRig b;
    wolf_out(b);  // at (2, 10.5, 0)
    b.seconds(1);
    place(b.r.fake, 2, 14, 10, 0);  // 12 m from the wolf, 14 m from its owner
    building(b.r.fake, 2, true);
    b.seconds(4);
    CHECK(!contains(b.r.fake.destroyed, 1234));
    place(b.r.fake, 2, 11, 10, 0);  // 9 m from the wolf
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));
}

// ---- where a beast comes to its owner (1.23). A player's report from a dedicated server: beasts brought back 2 m east
// of their owner stood in front of them now and then, took their blows or the foe's, and fell at once ----
TEST_CASE("beastmaster (1.23): a called beast comes behind its owner, opposite where their camera looks") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    b.look(1, 0, 11.6, 0, 0);  // the camera looks along +z
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(b.r.fake.spawns[0].x == doctest::Approx(0.0));
    CHECK(b.r.fake.spawns[0].z == doctest::Approx(-2.5));
    CHECK(b.r.fake.spawns[0].y == doctest::Approx(10.5));
}

TEST_CASE("beastmaster (1.23): a beast that comes back stands on ground its owner just walked over, behind them") {
    BeastRig b;
    wolf_out(b);
    b.spawnable(1);
    b.look(1, 0, 21.6, 0, 90);  // the camera looks along +x; the owner walks along +z, downhill
    for (int i = 1; i <= 6; ++i) {
        place(b.r.fake, 1, 0, 20.0 - i, 2.0 * i);
        b.seconds(1);
    }
    // at (0, 14, 12) now: the newest ground they stood on 2.5 to 6 m back is (0, 16, 8)
    building(b.r.fake, 1, true);
    b.seconds(2);
    REQUIRE(contains(b.r.fake.destroyed, 1234));
    building(b.r.fake, 1, false);
    b.seconds(5);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(b.r.fake.spawns[1].x == doctest::Approx(0.0));
    CHECK(b.r.fake.spawns[1].z == doctest::Approx(8.0));
    CHECK(b.r.fake.spawns[1].y == doctest::Approx(16.5));
}

TEST_CASE("beastmaster (1.23): ground walked over that lies where the camera looks is not taken; nor ground walked in the air") {
    BeastRig b;
    wolf_out(b);
    b.spawnable(2);
    b.look(1, 0, 11.6, 0, 180);  // the owner walks backwards along +z, the camera looking back along the way (-z)
    for (int i = 1; i <= 6; ++i) {
        place(b.r.fake, 1, 0, 10, 2.0 * i);
        b.seconds(1);
    }
    building(b.r.fake, 1, true);
    b.seconds(2);
    REQUIRE(contains(b.r.fake.destroyed, 1234));
    building(b.r.fake, 1, false);
    b.seconds(5);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(b.r.fake.spawns[1].x == doctest::Approx(0.0));
    CHECK(b.r.fake.spawns[1].z == doctest::Approx(14.5));  // 2.5 m behind them instead, opposite the camera
    // on the glider over a valley: what lies under them is no ground they stood on
    moving_as(b.r.fake, 1, 4);
    b.look(1, 0, 11.6, 12, 0);
    for (int i = 1; i <= 3; ++i) {
        place(b.r.fake, 1, 0, 30.0 - i, 12.0 + 3.0 * i);
        b.seconds(1);
    }
    moving_as(b.r.fake, 1, 0);  // landed at (0, 27, 21): no ground of theirs 2.5 to 6 m back
    b.seconds(3);
    REQUIRE(b.r.fake.spawns.size() == 3);
    CHECK(b.r.fake.spawns[2].z == doctest::Approx(18.5));
    CHECK(b.r.fake.spawns[2].y == doctest::Approx(27.5));
}

TEST_CASE("beastmaster (1.23): a second beast out stands beside the first, both behind; the leash brings a beast behind too") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.spawnable(2);
    b.look(1, 0, 11.6, 0, 0);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(b.r.fake.spawns[1].z == doctest::Approx(-2.5));
    CHECK(std::abs(b.r.fake.spawns[1].x) == doctest::Approx(1.5));
    place(b.r.fake, 1234, 130, 10, 0);  // the wolf far away: brought back at once
    b.seconds(1);
    REQUIRE(teleports_of(b.r.fake, 1234) == 1);
    const EmfTeleport& t = b.r.fake.teleports.back();
    CHECK(t.x == doctest::Approx(0.0));
    CHECK(t.z == doctest::Approx(-2.5));
}

// ---- falls (1.23): the same report asked for beasts that do not die of a fall (one that jumped after its owner off a
// cliff) ----
namespace {
// Entity `id`'s DynamicFallDamage, made (zeroed) only the first time.
ecs::DynamicFallDamage& fall_of(Fake& f, uint32_t id) {
    auto& v = f.components[{ecs::DynamicFallDamage::kHash, id}];
    if (v.size() != sizeof(ecs::DynamicFallDamage)) v.assign(sizeof(ecs::DynamicFallDamage), 0);
    return *reinterpret_cast<ecs::DynamicFallDamage*>(v.data());
}
}  // namespace

TEST_CASE("beastmaster (1.23): a beast out takes no fall damage: its fall's start follows it down; with fall_damage on the game's own") {
    BeastRig b;
    wolf_out(b);
    b.beast(60, kWolfGraph, 5, 5, kWildBeast, 100, 100);  // a wild wolf falls too
    for (uint32_t id : {1234u, 60u}) {
        fall_of(b.r.fake, id).wasFalling = true;
        fall_of(b.r.fake, id).fallStartAltitude = 50.0f;
    }
    place(b.r.fake, 1234, 2, 30, 0);
    place(b.r.fake, 60, 5, 30, 5);
    b.seconds(1);
    CHECK(fall_of(b.r.fake, 1234).fallStartAltitude == doctest::Approx(30.0));
    CHECK(fall_of(b.r.fake, 60).fallStartAltitude == doctest::Approx(50.0));  // not ours: the game's own
    // not while it does not fall, and never up
    fall_of(b.r.fake, 1234).wasFalling = false;
    fall_of(b.r.fake, 1234).fallStartAltitude = 50.0f;
    b.seconds(1);
    CHECK(fall_of(b.r.fake, 1234).fallStartAltitude == doctest::Approx(50.0));
    fall_of(b.r.fake, 1234).wasFalling = true;
    fall_of(b.r.fake, 1234).fallStartAltitude = 20.0f;  // it jumped up from 20 m
    b.seconds(1);
    CHECK(fall_of(b.r.fake, 1234).fallStartAltitude == doctest::Approx(20.0));
    // the setting on: falls hurt as the game makes them
    b.r.fake.settings["beastmaster.fall_damage"] = "1";
    fall_of(b.r.fake, 1234).fallStartAltitude = 50.0f;
    b.seconds(1);
    CHECK(fall_of(b.r.fake, 1234).fallStartAltitude == doctest::Approx(50.0));
}

// ---- why they stepped aside (1.23): the line at the bottom left and the log say it every time ----
TEST_CASE("beastmaster (1.23): the line says why the beasts stepped aside, and the log says when they go and come back") {
    BeastRig b;
    wolf_out(b);
    b.spawnable(4);
    b.seconds(1);
    building(b.r.fake, 1, true);
    b.seconds(2);
    CHECK(b.hud("out").find("Wolf (aside, building)") != std::string::npos);
    CHECK(logged(b.r.fake, "step aside: they build") == 1);
    building(b.r.fake, 1, false);
    b.seconds(5);
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
    CHECK(logged(b.r.fake, "come back after") == 1);
    place(b.r.fake, 2, 15, 10, 0);
    building(b.r.fake, 2, true);  // player 2 builds 15 m from player 1 (13 m from the wolf): too far
    b.seconds(3);
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
    place(b.r.fake, 2, 8, 10, 0);  // 8 m away
    b.seconds(2);
    CHECK(b.hud("out").find("Wolf (aside, a player builds near)") != std::string::npos);
    CHECK(logged(b.r.fake, "step aside: player 2 builds near") == 1);
    building(b.r.fake, 2, false);
    b.seconds(5);
    moving_as(b.r.fake, 1, 4);
    place(b.r.fake, 1, 0, 60, 0);
    b.seconds(2);
    CHECK(b.hud("out").find("Wolf (aside, in the air)") != std::string::npos);
    CHECK(logged(b.r.fake, "step aside: they are in the air (movement state 4)") == 1);
    moving_as(b.r.fake, 1, 0);
    place(b.r.fake, 1, 0, 10, 0);
    b.seconds(3);
    CHECK(b.reply("beastmaster.aside").find("step aside") != std::string::npos);
    b.seconds(2);
    CHECK(b.hud("out").find("Wolf (aside)") != std::string::npos);
    CHECK(logged(b.r.fake, "step aside: the aside command") == 1);
}

TEST_CASE("beastmaster: /beastmaster aside sends the beasts away until typed again; calling one brings them back") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.spawnable(5);
    CHECK(b.reply("beastmaster.aside").find("No beast of yours is out") != std::string::npos);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    CHECK(b.reply("beastmaster.aside").find("step aside") != std::string::npos);
    b.seconds(2);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) != b.r.fake.destroyed.end());
    b.seconds(5);
    CHECK(b.r.fake.spawns.size() == 1);  // away until called back
    CHECK(b.reply("beastmaster.aside").find("come back") != std::string::npos);
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 2);
    CHECK(b.reply("beastmaster.aside").find("step aside") != std::string::npos);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);  // a call ends it
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 4);  // the boar, and the wolf back
    CHECK(mana_paid(b.r.fake, 1, 15) == 2);
    // a guest's own
    CHECK(b.reply("beastmaster aside", 2, 0xBB).find("No beast of yours is out") != std::string::npos);
    const std::string help = b.reply("beastmaster");
    CHECK(help.find("aside") != std::string::npos);
}

TEST_CASE("beastmaster: an aside by the command ends with the last beast gone home, and a newly tamed beast brings the others back") {
    BeastRig b;
    b.reply("beastmaster.give boar");
    b.spawnable(3);
    CHECK(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    b.seconds(2);
    CHECK(b.reply("beastmaster.aside").find("step aside") != std::string::npos);
    b.seconds(2);
    CHECK(b.reply("beastmaster.dismiss").find("Boar goes home") != std::string::npos);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);  // a weakened wild wolf in front
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(5);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 50u) == b.r.fake.destroyed.end());  // stays
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
    // aside with a beast out, then a tame: the tamed one stays and the others come back
    CHECK(b.reply("beastmaster.aside").find("step aside") != std::string::npos);
    b.seconds(2);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 50u) != b.r.fake.destroyed.end());
    b.beast(51, "aed0ecec-8a98-4fd3-a450-ab4c508b0ad4", 0, 5, kWildBeast, 20, 100);  // a weakened wild boar
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(5);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 51u) == b.r.fake.destroyed.end());
    CHECK(b.hud("out").find("(aside") == std::string::npos);
    CHECK(b.r.fake.spawns.size() == 2);  // the boar's first call, and the wolf back
}

TEST_CASE("beastmaster: while aside by the command the wheel has Come back and the list says aside; picking it brings them back") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(3);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Come back") < 0);
    CHECK(b.reply("beastmaster.aside").find("Come back") != std::string::npos);  // says how
    b.seconds(2);
    const std::string list = b.reply("beastmaster.list");
    CHECK(list.find("Wolf - wolf, loyalty 1, aside") != std::string::npos);
    CHECK(list.find("/beastmaster aside") != std::string::npos);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 2);
    const auto w = b.r.fake.wheels[1];
    const int back = index_of(w.items, "Come back");
    REQUIRE(back >= 0);
    w.cb(kClient, back, w.user);
    b.seconds(1);
    CHECK(b.noted("Your beasts come back"));
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 2);
    CHECK(b.reply("beastmaster.list").find("Wolf - wolf, loyalty 1, out") != std::string::npos);
}

TEST_CASE("beastmaster: beasts also step aside while another player builds within 10 m of them, and come back when that player is gone") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(3);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    building(b.r.fake, 2, true);  // the guest builds 30 m away: too far
    b.seconds(3);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) == b.r.fake.destroyed.end());
    place(b.r.fake, 2, 11, 10, 0);  // now 9 m from the wolf
    b.seconds(2);
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) != b.r.fake.destroyed.end());
    CHECK(notes_with(b.r.fake, "a player builds near them") == 1);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call Wolf").find("is out already") != std::string::npos);
    b.reply("beastmaster.give boar");
    CHECK(b.reply("beastmaster.call Boar").find("while a player builds near you") != std::string::npos);
    place(b.r.fake, 2, 60, 10, 0);  // the builder walks off
    b.seconds(5);
    CHECK(b.r.fake.spawns.size() == 2);  // the wolf is back
}

TEST_CASE("beastmaster: building is noticed soon after it has lasted 1 s, not at the next check; aside off while still building says when they come") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(3);
    CHECK(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    building(b.r.fake, 1, true);
    b.steps(59);  // held less than 1 s, the next second's check over
    CHECK(!contains(b.r.fake.destroyed, 1234));
    b.steps(13);  // seen and looked at ten times a second: held just over 1 s, between two checks
    CHECK(std::find(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) != b.r.fake.destroyed.end());
    CHECK(b.reply("beastmaster.aside").find("step aside") != std::string::npos);
    const std::string off = b.reply("beastmaster.aside");
    CHECK(off.find("a few seconds after you stop building") != std::string::npos);
    CHECK(off != "Your beasts come back.");
    b.reply("beastmaster.give boar");
    CHECK(b.reply("beastmaster.call Boar").find("a few seconds after you stop building") != std::string::npos);
}

// ---- species_extra.lua: more beasts from a file beside Beastmaster's own (a creature pack that cannot be shared, a
// modder's own creature), read when the mod starts. The GUIDs here are made up. ----
namespace {
constexpr const char* kTrollGraph = "7e0d1c2b-3a4f-4b5c-8d6e-0f1a2b3c4d05";
constexpr const char* kTrollTemplate = "7e0d1c2b-3a4f-4b5c-8d6e-0f1a2b3c4d02";
constexpr const char* kOgreGraph = "7e0d1c2b-3a4f-4b5c-8d6e-0f1a2b3c4d15";
constexpr const char* kOgreTemplate = "7e0d1c2b-3a4f-4b5c-8d6e-0f1a2b3c4d12";
constexpr int kVukah = 3;

// Writes species_extra.lua beside the copied mod and lets the host reload it (`step`: a later write needs a later one),
// then plays a second so the world's data reaches the reloaded mod (as edit_main).
void extra_species(BeastRig& b, const std::string& lua, int step = 1) {
    write_later(b.folder + L"\\species_extra.lua", lua, step);
    b.host->check_reload_now();
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    b.seconds(1);
}

std::string entry(const char* id, const char* name, const char* tpl, const char* graph, const std::string& more = "") {
    return std::string("\t{ id = \"") + id + "\", name = \"" + name + "\", template = \"" + tpl + "\", graph = \"" +
           graph + "\"" + more + " },\n";
}
}  // namespace

TEST_CASE("beastmaster: a species_extra.lua beside the mod adds its beasts: known by graph and faction, tamed, listed, called with its template and health") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    CHECK(b.reply(std::string("beastmaster.species ") + kTrollGraph + " 3") == "unknown");
    extra_species(b, "return {\n" + entry("troll", "Troll", kTrollTemplate, kTrollGraph,
                                          ", plural = \"trolls\", factions = { [3] = true }, health_mul = 3, role_health = 3") + "}\n");
    CHECK(b.reply(std::string("beastmaster.species ") + kTrollGraph + " 3") == "troll");
    CHECK(b.reply(std::string("beastmaster.species ") + kTrollGraph + " 6") == "unknown");  // not its faction
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6") == "wolf");       // the mod's own stay
    b.beast(50, kTrollGraph, 0, 5, kVukah, 20, 100);
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming the troll") != std::string::npos);
    b.seconds(4);
    CHECK(b.noted("You tamed a troll: Troll"));
    CHECK(b.reply("beastmaster.list").find("1. Troll - troll, loyalty 1, out") != std::string::npos);
    b.reply("beastmaster.dismiss all");
    b.spawnable(1);
    b.seconds(11);
    CHECK(b.reply("beastmaster.call 1").find("comes") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kTrollTemplate);
    auto& h = component<ecs::Health>(b.r.fake, 1234);
    h.dataStorage[2] = 40;
    b.seconds(1);
    CHECK(h.dataStorage[3] == 80);  // 40 + 80 = 120 = 3 x 40
    CHECK(b.reply("beastmaster.give troll").find("troll") != std::string::npos);
}

TEST_CASE("beastmaster: a species_extra.lua beast is fed the bait its entry names; one without bait takes none") {
    BeastRig b;
    b.r.fake.item_names[kDogBait] = "Food_T2_Dog_Bait";
    extra_species(b, "return {\n" + entry("troll", "Troll", kTrollTemplate, kTrollGraph, ", bait = \"Food_T2_Dog_Bait\"") +
                         entry("ogre", "Ogre", kOgreTemplate, kOgreGraph) + "}\n");
    b.beast(50, kOgreGraph, 0, 5, kVukah, 100, 100);   // ahead (+z)
    b.beast(51, kTrollGraph, 5, 0, kVukah, 100, 100);  // to the right (+x)
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame") == "The ogre is too strong: beat it below 25 % health.");
    CHECK(b.reply("beastmaster.feed") == "The ogre takes no bait: beat it below 25 % health to tame it.");
    CHECK(b.r.fake.takes.empty());
    b.look(1, 0, 10.5, 0, 90);
    CHECK(b.reply("beastmaster.tame").find("or feed it: choose Feed with Dog Bait in your bag.") != std::string::npos);
    CHECK(b.reply("beastmaster.feed") == "You offer the troll some Dog Bait.");
    REQUIRE(b.r.fake.takes.size() == 1);
    CHECK(b.r.fake.takes.back().item == kDogBait);
}

TEST_CASE("beastmaster: a species_extra.lua beast whose bait the game does not know points at its entry") {
    BeastRig b;
    extra_species(b, "return {\n" + entry("ogre", "Ogre", kOgreTemplate, kOgreGraph, ", bait = \"No_Such_Item\"") + "}\n");
    b.beast(50, kOgreGraph, 0, 5, kVukah, 100, 100);
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.feed") == "The game has no item named No_Such_Item: check its bait in species_extra.lua.");
}

TEST_CASE("beastmaster: species_extra.lua entries without id, name, template or graph, or with a taken id, are skipped with a log line") {
    BeastRig b;
    CHECK(logged(b.r.fake, "species_extra") == 0);  // no file: nothing to say
    extra_species(b, "return {\n" + entry("wolf", "Grey wolf", kTrollTemplate, kTrollGraph) +
                         "\t{ name = \"Nameless\", template = \"" + kOgreTemplate + "\", graph = \"" + kOgreGraph + "\" },\n" +
                         "\t{ id = \"ghost\", name = \"Ghost\", template = \"" + kOgreTemplate + "\" },\n" +
                         "\t\"ogre\",\n" +
                         entry("troll", "Troll", kTrollTemplate, "7E0D1C2B-3A4F-4B5C-8D6E-0F1A2B3C4D05") + "}\n");
    CHECK(logged(b.r.fake, "species_extra.lua: entry 1 (wolf) skipped: the id wolf is taken") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: entry 2 skipped: it has no id") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: entry 3 (ghost) skipped: it has no graph") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: entry 4 skipped: not a table") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: 1 beast added (troll)") == 1);
    CHECK(b.reply(std::string("beastmaster.species ") + kTrollGraph + " 3") == "troll");  // its graph in any case
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6") == "wolf");
    CHECK(b.reply("beastmaster.give ghost").find("no species ghost") != std::string::npos);
}

TEST_CASE("beastmaster: a species_extra.lua that does not load or gives no list is logged; the mod runs on with its own beasts") {
    BeastRig b;
    extra_species(b, "return {\n\t{ id = \"troll\",\n");  // cut short
    CHECK(logged(b.r.fake, "species_extra.lua did not load:") == 1);
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6") == "wolf");
    extra_species(b, "return 5\n", 2);
    CHECK(logged(b.r.fake, "species_extra.lua gave no list of beasts") == 1);
    CHECK(b.reply("beastmaster.give wolf").find("added") != std::string::npos);
}

TEST_CASE("species_extra: an entry with a field Beastmaster cannot use is skipped, and the log names the field") {
    BeastRig b;
    auto bad = [&](const char* id, const std::string& more) { return entry(id, "Troll", kTrollTemplate, kTrollGraph, more); };
    extra_species(b, "return {\n" + bad("ice troll", "") + bad("t1", ", role_health = \"3\"") + bad("t2", ", tank = 1") +
                         bad("t3", ", factions = { 3 }") + bad("t4", ", scale = 0") + bad("t5", ", young = \"cub\"") +
                         bad("t6", ", colour_of = \"unicorn\"") + bad("t7", ", legend = true") +
                         bad("t8", ", rare_of = \"wolf\"") + bad("t9", ", ability = \"laser\"") +
                         bad("t10", ", breath = { \"fire\", 1 }") + bad("t11", ", bonus = { runes = 3 }") +
                         bad("t12", ", bait = 5") + entry("t13", "Troll", "troll", kTrollGraph) +
                         bad("t14", ", helth_mul = 3") + bad("t15", ", armoured = { [4] = \"x\" }") + "}\n");
    auto skipped = [&](int i, const char* id, const std::string& why) {
        const std::string line = "species_extra.lua: entry " + std::to_string(i) + " (" + id + ") skipped: " + why;
        CHECK_MESSAGE(logged(b.r.fake, line) == 1, line);
    };
    skipped(1, "ice troll", "its id may only have letters, digits, _ and -");
    skipped(2, "t1", "role_health must be a number above 0");
    skipped(3, "t2", "tank must be true or false");
    skipped(4, "t3", "factions must look like { [6] = true }");
    skipped(5, "t4", "scale must be a number above 0");
    skipped(6, "t5", "young must be a GUID");
    skipped(7, "t6", "colour_of names no beast (unicorn)");
    skipped(8, "t7", "a legend needs colour_of");
    skipped(9, "t8", "rare_of needs chance");
    skipped(10, "t9", "ability names none of Beastmaster's (laser)");
    skipped(11, "t10", "breath must look like { \"fire\", 1.0, 0.8 }");
    skipped(12, "t11", "bonus must look like { runes = { 3, 5 }, rune2 = 0.1, gear = 0.05, gear_rarity = \"epic\" }");
    skipped(13, "t12", "bait must be text");
    skipped(14, "t13", "template must be a GUID");
    skipped(16, "t15", "armoured must look like { [1] = \"<GUID>\" } (1 hide, 2 bone, 3 metal)");
    // an unknown field is a typo more often than not: said, but the beast is there
    CHECK(logged(b.r.fake, "species_extra.lua: entry 15 (t14) has a field Beastmaster does not know: helth_mul") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: 1 beast added (t14)") == 1);
}

TEST_CASE("species_extra: like takes over what the entry leaves out, never what makes the other beast itself") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}, {"bait_wolf", "Food_T2_Dog_Bait"}});
    b.r.fake.item_names[kDogBait] = "Food_T2_Dog_Bait";
    extra_species(b, "return {\n\t{ id = \"direwolf\", name = \"Dire wolf\", template = \"" + std::string(kTrollTemplate) +
                         "\", like = \"wolf\", min_scale = 1.5, role_health = 2 },\n" +
                         "\t{ id = \"trollwolf\", name = \"Troll wolf\", template = \"" + kOgreTemplate + "\", graph = \"" +
                         kOgreGraph + "\", like = \"direwolf\" },\n" +
                         "\t{ id = \"ghost\", name = \"Ghost\", template = \"" + kOgreTemplate + "\", like = \"unicorn\" },\n" +
                         "\t{ id = \"cart\", name = \"Cart\", template = \"" + kOgreTemplate + "\", like = \"packmule\" },\n}\n");
    CHECK(logged(b.r.fake, "species_extra.lua: 2 beasts added (direwolf, trollwolf)") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: entry 3 (ghost) skipped: like names no beast (unicorn)") == 1);
    CHECK(logged(b.r.fake, "species_extra.lua: entry 4 (cart) skipped: like names a pack beast (packmule)") == 1);
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 1.6") == "direwolf");  // the wolf's graph and faction
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 1") == "wolf");
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 4 1.6") == "hound");
    CHECK(b.reply(std::string("beastmaster.species ") + kOgreGraph + " 3") == "trollwolf");  // its own graph: no limits of the wolf's
    b.beast(50, kOgreGraph, 0, 5, kVukah, 100, 100);
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.feed") == "You offer the troll wolf some Dog Bait.");  // the wolf's bait, by its setting
}

TEST_CASE("species_extra: on the wolf's graph a size from 1.3 is free; on the sabretooth's and the boar's the mod's own beasts come first") {
    BeastRig b;
    extra_species(b, "return {\n\t{ id = \"w\", name = \"W\", template = \"" + std::string(kTrollTemplate) + "\", like = \"wolf\", min_scale = 1.3 },\n" +
                         "\t{ id = \"s\", name = \"S\", template = \"" + kTrollTemplate + "\", like = \"sabretooth\", min_scale = 1.3 },\n" +
                         "\t{ id = \"p\", name = \"P\", template = \"" + kTrollTemplate + "\", like = \"boar\", min_scale = 1.2 },\n}\n");
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 1.3") == "w");
    CHECK(b.reply("beastmaster.species 9c1b120e-4901-495c-9cc0-5de134fbe140 6 1.3") == "bear");
    CHECK(b.reply("beastmaster.species aed0ecec-8a98-4fd3-a450-ab4c508b0ad4 6 1.2") == "aurochs");
}

TEST_CASE("species_extra: a beast on another's graph without a size of its own is never taken for one in the wild") {
    BeastRig b;
    extra_species(b, "return {\n\t{ id = \"direwolf\", name = \"Dire wolf\", template = \"" + std::string(kTrollTemplate) +
                         "\", like = \"wolf\" },\n}\n");
    CHECK(logged(b.r.fake, "species_extra.lua: entry 1 (direwolf) runs the wolf's graph and gives no min_scale, max_scale or factions: "
                           "a wild one is taken for a wolf") == 1);
    CHECK(b.reply(std::string("beastmaster.species ") + kWolfGraph + " 6 1.6") == "unknown");
    CHECK(b.reply("beastmaster.give direwolf").find("added") != std::string::npos);  // it can still be had
}

TEST_CASE("species_extra: a beast whose id has a hyphen keeps its place in the journal over a save") {
    BeastRig b;
    write(b.data, "u 0x00000000000000aa ice-troll,wolf\n");
    extra_species(b, "return {\n" + entry("ice-troll", "Ice troll", kTrollTemplate, kTrollGraph) + "}\n");
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.journal").find("Your journal: 2 of ") == 0);
}

TEST_CASE("wild beasts: a species_extra.lua beast with a pack comes as a wild beast too") {
    BeastRig b({{"wild_bear_minutes", "1"}});
    for (const char* t : {kBearTemplate, kAurochsTemplate, kSnakeTemplate}) b.r.fake.missing_templates.insert(guid_bytes(t));
    no_rare_snakes(b.r.fake);
    extra_species(b, "return {\n" + entry("troll", "Troll", kTrollTemplate, kTrollGraph, ", pack = \"a private pack\"") + "}\n");
    b.spawnable(2);
    b.seconds(61);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns.back().guid) == kTrollTemplate);
}

// ---- talents: points from loyalty, spent at a stable, kept with the world ----
namespace {
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
// Player 2's wolves Grey and Wolf 2 at loyalty 4 (60 points: 3 talent points each) from a save; a built stable 3 m from
// player 2 (at 30, 10, 0).
void guest_wolves(BeastRig& b) {
    write(b.data, "b 0x00000000000000bb wolf 0 0 Grey\nb 0x00000000000000bb wolf 0 0 Wolf 2\n"
                  "y 0x00000000000000bb 60 Grey\ny 0x00000000000000bb 60 Wolf 2\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    flame_altar(b, 900, 30, 0);
    stable_prop(b, 961, 33, 10, 0);
    b.seconds(32);  // the next search of the world finds it
}
}  // namespace

TEST_CASE("talent: a beast gets a point for each loyalty above 1; the new loyalty's note says so") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    CHECK(has(b.reply("beastmaster.talents Wolf"), "Wolf's talents: no points yet (one for each loyalty above 1)"));
    for (uint32_t i = 0; i < 10; ++i) {
        creature(b, 100 + i, 0, 10, kSkeletonFoe);
        deliver(b.r.fake, "HitEvent", hit_event(1234, 100 + i));
        deliver(b.r.fake, "EntityDiedEvent", died_event(100 + i));
        b.seconds(1);
    }
    CHECK(b.noted("Wolf reached loyalty 2: a talent point to spend at a stable."));
    const std::string list = b.reply("beastmaster talents Wolf");
    CAPTURE(list);
    CHECK(has(list, "Wolf's talents: 1 point (1 left)"));
    for (const char* line : {"Strength 0/5: +4 % damage a point", "Toughness 0/5: +5 % health a point",
                             "Swiftness 0/3: +4 % speed a point",
                             "Second Wind 0/1: a killing blow leaves it at 20 % health, then 5 min before it works again",
                             "Ambush 0/2: +50 % damage a point on its first hit in a fight",
                             "Guard 0/2: no damage for the first 3 s of a fight (5 s with 2 points), once every 30 s",
                             "Menace 0/3: draws 10 % more of the monsters a point",
                             "Taunt 0/2: roars when a monster near it hits you: the monsters within 10 m turn on it for 6 s, "
                             "every 45 s (30 s with 2 points)"})
        CHECK(has(list, line));
    b.reply("beastmaster.loyalty Wolf 10");
    CHECK(has(b.reply("beastmaster.talents 1"), "Wolf's talents: 9 points (9 left)"));
}

TEST_CASE("talent: spending and reset at a stable; refused away from one, when full or when no point is left") {
    BeastRig b;
    guest_wolves(b);
    auto say = [&](const std::string& c) { return b.reply(c, 2, 0xBB); };
    CHECK(say("beastmaster talent Grey strength") == "Grey: Strength 1/5, +4 % damage (2 points left).");
    CHECK(say("beastmaster.talent Grey Strength") == "Grey: Strength 2/5, +8 % damage (1 point left).");
    CHECK(say("beastmaster talent 1 STRENGTH") == "Grey: Strength 3/5, +12 % damage (0 points left).");
    CHECK(say("beastmaster talent Grey toughness") == "Grey has no talent point left (3 of 3 spent).");
    CHECK(has(say("beastmaster.talents Grey"), "Strength 3/5: +12 % damage"));
    CHECK(say("beastmaster talents Grey reset") == "Grey's talents are reset: 3 points to spend.");
    CHECK(has(say("beastmaster.talents Grey"), "Grey's talents: 3 points (3 left)"));
    CHECK(say("beastmaster talent Wolf 2 second wind") ==
          "Wolf 2: Second Wind 1/1, a killing blow leaves it at 20 % health, then 5 min before it works again "
          "(2 points left).");
    CHECK(say("beastmaster talent Wolf 2 Second_Wind") == "Wolf 2's Second Wind is full (1/1).");
    CHECK(say("beastmaster talent Wolf 2 guard") ==
          "Wolf 2: Guard 1/2, no damage for the first 3 s of a fight, once every 30 s (1 point left).");
    const std::string which = "A talent is Strength, Toughness, Swiftness, Second Wind, Ambush, Guard, Menace or Taunt: "
                              "/beastmaster talent "
                              "<name or number> <talent>";
    CHECK(say("beastmaster talent Grey shield") == which);
    CHECK(say("beastmaster talent Grey") == which);
    CHECK(say("beastmaster talent Nobody strength") == "No such beast (/beastmaster list shows yours).");
    CHECK(say("beastmaster talents Nobody") == "No such beast (/beastmaster list shows yours).");
    place(b.r.fake, 2, 60, 10, 0);  // 27 m from the stable
    CHECK(say("beastmaster talent Grey ambush") == "Go to a stable (an animal bed in your base) within 10 m to do that.");
    CHECK(say("beastmaster talents Grey reset") == "Go to a stable (an animal bed in your base) within 10 m to do that.");
    CHECK(has(say("beastmaster talents Grey"), "Grey's talents: 3 points (3 left)"));  // a list anywhere
}

// A world saved by Beastmaster 1.25.0, the version players update from: every kind of line that version writes, in its order.
const char* const kSave1250 =
    "m 0x00000000000000aa aggressive\nm 0x00000000000000bb passive\n"
    "b 0x00000000000000aa white_wolf 0 1 Snow\nb 0x00000000000000aa bear 0 0 Old Bruin\n"
    "b 0x00000000000000aa golden_snake 45 0 Goldie\nb 0x00000000000000aa aurochs 0 0 Tusk\n"
    "b 0x00000000000000aa lion 0 0 Leo\nb 0x00000000000000aa hound 0 0 Rex 2\n"
    "b 0x00000000000000aa sabretooth 0 0 Moss\nb 0x00000000000000aa rat 0 0 Pip\n"
    "b 0x00000000000000aa packllama 0 0 Pack llama\nb 0x00000000000000bb wolf 0 0 Snow\n"
    "y 0x00000000000000aa 450 Snow\na 0x00000000000000aa Snow\n"
    "t 0x00000000000000aa strength:2,guard:1 Snow\ny 0x00000000000000aa 60 Old Bruin\n"
    "g 0x00000000000000aa 0.5000 300.0,10.0,0.0 Tusk\ny 0x00000000000000bb 30 Snow\ns 1\n"
    "k 50.00 10.00 50.00 -\nr 320.00 10.00 40.00 5879f304-0050-4ecb-96f4-5cc0e66155d9 0.0000 0.7071 0.0000 0.7071\n"
    "q 300.0 10.0 0.0 -\nc 0x00000000000000aa 273 7 0 0\nc 0x00000000000000aa 546 1 12 3";

TEST_CASE("update: a world saved by 1.25.0 loads whole: beasts, names, loyalty, talents, modes, places, training and the pack's bag") {
    BeastRig b;
    write(b.data, kSave1250);
    b.spawnable(1);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 1);  // Snow was out: it comes back, alone
    for (int load = 0; load < 2; ++load) {
        const std::string list = b.reply("beastmaster.list");
        CAPTURE(list);
        for (const char* name : {"1. Snow - ", "2. Old Bruin - ", "3. Goldie - ", "4. Tusk - ", "5. Leo - ", "6. Rex 2 - ", "7. Moss - ",
                                 "8. Pip - ", "Pack llama"})
            CHECK(has(list, name));
        CHECK(has(b.reply("beastmaster.talents Snow"), "Strength 2/5"));
        CHECK(has(b.reply("beastmaster.train"), "Tusk trains at the Training Grounds at 300, 10, 0"));
        b.reply("beastmaster.mode aggressive");  // saves the world anew
        b.seconds(1);
        const std::string saved = b.saved();
        CAPTURE(saved);
        // each line of the old save is still there (a rest runs on)
        std::istringstream lines(kSave1250);
        for (std::string line; std::getline(lines, line);) {
            CAPTURE(line);
            if (!has(line, " Goldie") && !has(line, "g 0x")) CHECK(has("\n" + saved + "\n", "\n" + line + "\n"));
        }
        CHECK(has(saved, "300.0,10.0,0.0 Tusk"));
        b.spawnable(1);
        b.r.fake.session = 3;  // and what this version saved loads the same
        fire_load(1);
        b.seconds(2);
    }
}

TEST_CASE("talent: spent points are kept with the world; a release forgets them, a rename keeps them; 1.6.0 and 1.2.0 saves load with none spent") {
    BeastRig b;
    // a Beastmaster 1.6.0 save: modes, beasts, loyalty, active flags, stabled, a mark
    write(b.data, "m 0x00000000000000aa passive\nb 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "y 0x00000000000000aa 60 Fang\ny 0x00000000000000aa 30 Tusk\na 0x00000000000000aa Fang\ns 1\n"
                  "k 50.00 10.00 50.00 -\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    const std::string list = b.reply("beastmaster.list");
    CHECK(has(list, "1. Fang - wolf, loyalty 4, at home, active"));
    CHECK(has(list, "2. Tusk - boar, loyalty 3, at home"));
    CHECK(has(b.reply("beastmaster.talents Fang"), "Fang's talents: 3 points (3 left)"));
    at_stable(b);
    b.reply("beastmaster.talent Fang strength");
    b.reply("beastmaster.talent Fang strength");
    CHECK(b.reply("beastmaster.talent Fang guard") ==
          "Fang: Guard 1/2, no damage for the first 3 s of a fight, once every 30 s (0 points left).");
    b.seconds(1);
    const std::string saved = b.saved();
    CAPTURE(saved);
    for (const char* line : {"t 0x00000000000000aa strength:2,guard:1 Fang", "m 0x00000000000000aa passive",
                             "y 0x00000000000000aa 60 Fang", "y 0x00000000000000aa 30 Tusk", "a 0x00000000000000aa Fang",
                             "\ns 1", "k 50.00 10.00 50.00 -"})
        CHECK(has(saved, line));
    b.reply("beastmaster.rename Fang Rex");
    CHECK(has(b.saved(), "t 0x00000000000000aa strength:2,guard:1 Rex"));
    b.r.fake.session = 3;  // the world loads again
    fire_load(1);
    b.seconds(1);
    const std::string again = b.reply("beastmaster.talents Rex");
    CAPTURE(again);
    CHECK(has(again, "Rex's talents: 3 points (0 left)"));
    CHECK(has(again, "Strength 2/5: +8 % damage"));
    CHECK(has(again, "Guard 1/2: no damage for the first 3 s of a fight, once every 30 s"));
    b.reply("beastmaster.release Rex");
    CHECK(b.reply("beastmaster.release Rex") == "Rex is gone: you let it go.");
    CHECK_FALSE(has(b.saved(), "\nt "));
    // a Beastmaster 1.2.0 save: beasts only
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\n");
    b.r.fake.session = 4;
    fire_load(1);
    b.seconds(1);
    CHECK(has(b.reply("beastmaster.talents Fang"), "Fang's talents: no points yet"));
    b.reply("beastmaster.mode aggressive");
    b.seconds(1);
    CHECK(has(b.saved(), "b 0x00000000000000aa wolf 0 0 Fang"));
    CHECK_FALSE(has(b.saved(), "\nt "));
}

TEST_CASE("talent: points spent beyond loyalty stay; none can be spent; the list says how many too many") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.loyalty Wolf 4");
    at_stable(b);
    for (int i = 0; i < 3; ++i) b.reply("beastmaster.talent Wolf strength");
    CHECK(b.reply("beastmaster.loyalty Wolf 2") ==
          "Wolf's loyalty is now 2. Talents: 1 point (2 too many: reset to choose again).");
    const std::string list = b.reply("beastmaster.talents Wolf");
    CHECK(has(list, "Wolf's talents: 1 point (2 too many: reset to choose again)"));
    CHECK(has(list, "Strength 3/5: +12 % damage"));
    CHECK(b.reply("beastmaster.talent Wolf guard") == "Wolf has 2 talent points spent too many: reset to choose again.");
    b.seconds(1);
    CHECK(has(b.saved(), "t 0x00000000000000aa strength:3 Wolf"));
    CHECK(b.reply("beastmaster.talents Wolf reset") == "Wolf's talents are reset: 1 point to spend.");
}

TEST_CASE("talent: t lines from another version: an unknown talent is skipped, a rank over the most is cut to it, a name with no beast is ignored") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\ny 0x00000000000000aa 450 Fang\n"
                  "t 0x00000000000000aa strength:9,shield:2,guard:1 Fang\nt 0x00000000000000aa ambush:1 Nobody\n"
                  "t 0x00000000000000aa nonsense Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    const std::string list = b.reply("beastmaster.talents Fang");
    CAPTURE(list);
    CHECK(has(list, "Fang's talents: 9 points (3 left)"));
    CHECK(has(list, "Strength 5/5: +20 % damage"));
    CHECK(has(list, "Guard 1/2"));
    b.reply("beastmaster.mode passive");  // a change: the world's data is written
    b.seconds(1);
    const std::string saved = b.saved();
    CAPTURE(saved);
    CHECK(has(saved, "t 0x00000000000000aa strength:5,guard:1 Fang"));
    CHECK_FALSE(has(saved, "Nobody"));
    CHECK_FALSE(has(saved, "shield"));
}

// ---- talents on a beast out: Strength, Toughness, Swiftness ----
namespace {
// Movement's storage [1] (C index): its multiplier, which Swiftness multiplies (mods/beastmaster/talents.lua
// SPEED_ENTRIES).
float speed_of(BeastRig& b, uint32_t id) { return now_of<ecs::Movement>(b, id).dataStorage[1]; }
void a_tenth(BeastRig& b) { b.steps(6); }  // every beast and monster had a turn (pace.lua)
void one_step(BeastRig& b) {
    b.r.fake.tick += 1;
    b.host->tick(kServer);
}
}  // namespace

TEST_CASE("talent: Strength and Toughness go on top of role and loyalty, at once on a beast out and on the next call") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.loyalty Wolf 3");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    at_stable(b);
    b.seconds(1);
    const double f = 1 + 2.0 / 9 * 0.2;  // loyalty 3
    REQUIRE(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * f));
    REQUIRE(now_of<ecs::Health>(b, 1234).dataStorage[3] == 25);  // 100 x 1.2 x f - 100, rounded
    b.reply("beastmaster.talent Wolf strength");
    b.reply("beastmaster.talent Wolf strength");
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * f * 1.08));  // at once
    b.reply("beastmaster.talents Wolf reset");
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * f));
    b.reply("beastmaster.talent Wolf toughness");
    b.reply("beastmaster.talent Wolf strength");
    one_step(b);
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 32);  // 100 x 1.2 x f x 1.05 - 100, rounded
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * f * 1.04));
    b.reply("beastmaster.dismiss Wolf");
    next_beast(b, 1235);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::Health>(b, 1235).dataStorage[3] == 32);
    CHECK(now_of<ecs::DamageMod>(b, 1235).dataStorage[2] == doctest::Approx(1.15 * f * 1.04));
}

TEST_CASE("talent: Swiftness multiplies the Movement multiplier, kept when the game slows it; reset gives the game's value back; no Swiftness leaves Movement alone") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.loyalty Wolf 4");
    next_beast(b, 1234);
    component<ecs::Movement>(b.r.fake, 1234).dataStorage[1] = 1.0f;
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    at_stable(b);
    b.seconds(1);
    CHECK(speed_of(b, 1234) == 1.0f);  // no Swiftness yet: as the game made it
    for (int i = 0; i < 3; ++i) b.reply("beastmaster.talent Wolf swiftness");
    CHECK(speed_of(b, 1234) == doctest::Approx(1.12));  // at once
    live_of<ecs::Movement>(b, 1234).dataStorage[1] -= 0.5f;  // slow ground: the game takes an amount off
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(0.56));
    b.seconds(2);
    CHECK(speed_of(b, 1234) == doctest::Approx(0.56));  // not again on top of itself
    b.reply("beastmaster.talents Wolf reset");
    CHECK(speed_of(b, 1234) == doctest::Approx(0.5));
    live_of<ecs::Movement>(b, 1234).dataStorage[1] = 0.8f;  // the game's own from now on
    b.seconds(2);
    CHECK(speed_of(b, 1234) == doctest::Approx(0.8));
    next_beast(b, 1235);
    component<ecs::Movement>(b.r.fake, 1235).dataStorage[1] = 0.7f;
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Boar").find("comes") != std::string::npos);
    b.seconds(2);
    CHECK(speed_of(b, 1235) == doctest::Approx(0.7));
}

// ---- talents in fights: Guard, Second Wind, Ambush ----
namespace {
// A hit from `source` on `target` that changed its health by `change` (negative: damage).
std::vector<uint8_t> hit(uint32_t source, uint32_t target, int32_t change) {
    auto e = hit_event(source, target);
    std::memcpy(&e[offsetof(ecs::HitEvent, healthChange)], &change, 4);
    return e;
}
// The game's minimum health of `id` (Health storage [1]): the floor Guard and Second Wind hold.
int32_t floor_of(BeastRig& b, uint32_t id) { return now_of<ecs::Health>(b, id).dataStorage[1]; }
// Player 1's wolf (loyalty 10: 9 points) out as entity 1234 with 100 of 100 health, at a stable, with the talents
// `spend` spent; foe 70 (a skeleton, 100 of 100) beside it.
void wolf_with(BeastRig& b, const std::vector<std::string>& spend) {
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.loyalty Wolf 10");
    next_beast(b, 1234);
    component<ecs::Movement>(b.r.fake, 1234).dataStorage[1] = 1.0f;
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 1;  // it guards its owner
    at_stable(b);
    for (const auto& t : spend) REQUIRE(b.reply("beastmaster.talent Wolf " + t).rfind("Wolf: ", 0) == 0);
    creature(b, 70, 0, 10, kSkeletonFoe);
    b.seconds(1);
    b.r.fake.attr_adds.clear();
    b.r.fake.damages.clear();
}
}  // namespace

TEST_CASE("talent: Guard: the first seconds of a fight take no damage, the opening hit healed back; a hit after 10 s quiet starts a new fight") {
    BeastRig b;
    wolf_with(b, {"guard"});
    REQUIRE(floor_of(b, 1234) == 0);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 70;  // the foe's opening hit: 30
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -30));
    CHECK(b.added(1234, EMF_ATTR_HEALTH, 30));  // healed back
    CHECK(floor_of(b, 1234) == 100);            // its health when the fight started
    b.seconds(2);
    b.r.fake.attr_adds.clear();
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -10));  // in the fight: the floor holds, nothing healed back
    CHECK(b.r.fake.attr_adds.empty());
    CHECK(floor_of(b, 1234) == 100);
    b.seconds(2);  // 4 s after the fight started: 3 s of Guard are over
    CHECK(floor_of(b, 1234) == 0);
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -10));  // still the same fight (2 s after the last hit)
    CHECK(floor_of(b, 1234) == 0);
    b.reply("beastmaster.talent Wolf guard");  // 2 points: 5 s, from the next fight
    b.seconds(27);  // the fight is over (10 s quiet), and Guard worked 31 s ago (at most once every 30 s)
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 60;
    b.r.fake.attr_adds.clear();
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -10));  // its own hit starts the next fight
    CHECK(b.r.fake.attr_adds.empty());
    CHECK(floor_of(b, 1234) == 60);
    b.seconds(4);
    CHECK(floor_of(b, 1234) == 60);
    b.seconds(2);
    CHECK(floor_of(b, 1234) == 0);
}

TEST_CASE("talent: Second Wind: a killing blow leaves it at 20 %; then 5 minutes before it works again") {
    BeastRig b;
    wolf_with(b, {"second wind"});
    CHECK(floor_of(b, 1234) == 1);  // ready: a killing blow leaves it at 1
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 1;
    one_step(b);
    CHECK(b.added(1234, EMF_ATTR_HEALTH, 19));  // up to 20 of 100
    CHECK(notes_with(b.r.fake, "Wolf gets up again: Second Wind (5 min before it works again).") == 1);
    CHECK(floor_of(b, 1234) == 0);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 40;
    b.seconds(290);
    CHECK(floor_of(b, 1234) == 0);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 1;  // within the 5 minutes: nothing
    one_step(b);
    CHECK(notes_with(b.r.fake, "Wolf gets up again") == 1);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 40;
    b.seconds(11);
    CHECK(floor_of(b, 1234) == 1);  // ready again
}

TEST_CASE("talent: Ambush: the first damaging hit in a fight deals 50 % more a point; a bonus that kills is its owner's") {
    BeastRig b;
    wolf_with(b, {"ambush"});
    using Hit = std::tuple<uint32_t, uint32_t, int32_t>;
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 60;
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -40));
    REQUIRE(b.r.fake.damages.size() == 1u);
    CHECK(b.r.fake.damages[0] == Hit{1234, 70, 20});
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -10));  // its next hit: nothing more
    CHECK(b.r.fake.damages.size() == 1u);
    b.reply("beastmaster.talent Wolf ambush");
    b.seconds(11);  // 10 s quiet: the next hit starts a new fight
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -5));   // the foe hits first: the fight starts, Ambush waits
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -0));   // a hit that deals nothing: still waits
    CHECK(b.r.fake.damages.size() == 1u);
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -20));
    REQUIRE(b.r.fake.damages.size() == 2u);
    CHECK(b.r.fake.damages[1] == Hit{1234, 70, 20});  // 2 points: +100 %
    b.seconds(11);
    creature(b, 71, 0, 12, kSkeletonFoe);
    b.r.fake.attrs[{71, EMF_ATTR_HEALTH}] = 26;  // 26 of 100 after the hit: the bonus kills it
    deliver(b.r.fake, "HitEvent", hit(1234, 71, -26));
    REQUIRE(b.r.fake.damages.size() == 3u);
    CHECK(b.r.fake.damages[2] == Hit{1, 71, 26});  // the owner's: the XP and loot are theirs
}

TEST_CASE("talent: Ambush never hits a player or a player's ally, nor a foe its hit already handed to the owner") {
    BeastRig b;
    wolf_with(b, {"ambush"});
    using Hit = std::tuple<uint32_t, uint32_t, int32_t>;
    creature(b, 80, 5, 5, kPlayerAlly);  // another player's beast
    deliver(b.r.fake, "HitEvent", hit(1234, 2, -10));
    deliver(b.r.fake, "HitEvent", hit(1234, 80, -10));
    CHECK(b.r.fake.damages.empty());
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 20;  // 20 of 100: the XP credit hands the killing blow to the owner
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -30));
    REQUIRE(b.r.fake.damages.size() == 1u);
    CHECK(b.r.fake.damages[0] == Hit{1, 70, 20});
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -10));  // its first damaging hit in this fight was spent
    CHECK(b.r.fake.damages.size() == 1u);
}

TEST_CASE("talent: guard and second wind together: the higher floor while Guard lasts, then Second Wind's, then the game's") {
    BeastRig b;
    wolf_with(b, {"guard", "second wind"});
    CHECK(floor_of(b, 1234) == 1);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 80;
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -20));
    CHECK(floor_of(b, 1234) == 100);
    b.seconds(4);
    CHECK(floor_of(b, 1234) == 1);  // Guard is over; Second Wind is ready
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 1;
    one_step(b);
    CHECK(b.added(1234, EMF_ATTR_HEALTH, 19));
    CHECK(floor_of(b, 1234) == 0);  // neither: the game's minimum
}

TEST_CASE("talent: a minimum health the game writes itself while a floor is held is the one it gets back") {
    BeastRig b;
    wolf_with(b, {"second wind"});
    REQUIRE(floor_of(b, 1234) == 1);
    live_of<ecs::Health>(b, 1234).dataStorage[1] = 5;
    b.seconds(1);
    CHECK(floor_of(b, 1234) == 1);
    b.reply("beastmaster.talents Wolf reset");
    b.seconds(1);
    CHECK(floor_of(b, 1234) == 5);
}

TEST_CASE("talent: a beast sent home mid-fight leaves nothing behind; its next call starts a fresh fight") {
    BeastRig b;
    wolf_with(b, {"guard", "second wind", "swiftness"});
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 90;
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -10));
    REQUIRE(floor_of(b, 1234) == 100);
    REQUIRE(speed_of(b, 1234) == doctest::Approx(1.04));
    b.reply("beastmaster.dismiss Wolf");
    // the game gives the id to another creature: nothing of the wolf's is written on it
    component<ecs::Health>(b.r.fake, 1234);
    component<ecs::Movement>(b.r.fake, 1234).dataStorage[1] = 1.0f;
    b.seconds(5);
    CHECK(floor_of(b, 1234) == 0);
    CHECK(speed_of(b, 1234) == 1.0f);
    next_beast(b, 1235);
    b.seconds(6);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(floor_of(b, 1235) == 1);  // Second Wind ready
    b.seconds(19);                  // Guard worked 31 s ago (once every 30 s, also across a call)
    b.r.fake.attrs[{1235, EMF_ATTR_HEALTH}] = 90;
    b.r.fake.attr_adds.clear();
    deliver(b.r.fake, "HitEvent", hit(70, 1235, -10));  // the opening hit of its own fight
    CHECK(b.added(1235, EMF_ATTR_HEALTH, 10));
    CHECK(floor_of(b, 1235) == 100);
}

TEST_CASE("talent: a reset while out takes Second Wind's floor off at the next step") {
    BeastRig b;
    wolf_with(b, {"second wind"});
    REQUIRE(floor_of(b, 1234) == 1);
    b.reply("beastmaster.talents Wolf reset");
    one_step(b);
    CHECK(floor_of(b, 1234) == 0);
}

// ---- the beast's tab of the Beasts window ----
namespace {
// three_beasts with Fang at loyalty 3 (2 talent points) out as entity 1234, the host at a stable with the window open.
void fang_window(BeastRig& b) {
    three_beasts(b);
    b.reply("beastmaster.loyalty Fang 3");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);
    at_stable(b);
    b.seconds(1);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
}
bool lit(const Fake::Win& w, const std::string& key) { return (flags_at(w, key) & EMF_UI_SELECTED) != 0u; }
bool off(const Fake::Win& w, const std::string& key) { return (flags_at(w, key) & EMF_UI_DISABLED) != 0u; }
// The window's picture row, or -1.
int image_row(const Fake::Win& w) {
    for (size_t i = 0; i < w.widgets.size(); ++i)
        if (w.widgets[i].type == EMF_UI_IMAGE) return static_cast<int>(i);
    return -1;
}
// The icon of the window's picture row as last drawn (0: none).
uint32_t picture(BeastRig& b) {
    const int i = image_row(shown(b));
    return i < 0 ? 0u : shown(b).widgets[static_cast<size_t>(i)].icon;
}
}  // namespace

TEST_CASE("beast tab: the selected beast's portrait turns under its name (EMF's picture of its kind, loaded once)") {
    BeastRig b;
    with_images(b.r.api);  // a v26 core
    fang_window(b);
    CHECK(image_row(shown(b)) == -1);  // the Stable tab has none
    CHECK(b.r.fake.images_loaded.empty());
    click(b, "beast.Fang");
    {
        const Fake::Win& w = shown(b);
        const int pic = image_row(w);
        REQUIRE(pic > 0);
        CHECK(w.texts[static_cast<size_t>(pic - 1)] == "Fang");  // right under its name
        CHECK(w.widgets[static_cast<size_t>(pic)].icon == 50u);
        CHECK(w.widgets[static_cast<size_t>(pic)].fps == 8u);
        // 6 lines: with the picture the tab's last row (Make active, Store, Release) still fits a window of 85 % of a
        // 995 px high game window, as the tab with every talent is
        CHECK(w.widgets[static_cast<size_t>(pic)].height == doctest::Approx(6.0));
    }
    CHECK(b.r.fake.images_loaded == std::vector<std::string>{"portrait:beastmaster.wolf"});
    click(b, "tab.stable");
    CHECK(picture(b) == 0u);
    click(b, "tab.beast");
    CHECK(picture(b) == 50u);
    click(b, "beast.Tusk");  // the boar
    CHECK(picture(b) == 51u);
    click(b, "beast.Fang");
    CHECK(picture(b) == 50u);
    CHECK(b.r.fake.images_loaded == std::vector<std::string>{"portrait:beastmaster.wolf", "portrait:beastmaster.boar"});
}

TEST_CASE("beast tab: without its picture (not drawn, or a core before v26) the tab has no picture row and no gap") {
    for (bool v26 : {true, false}) {
        CAPTURE(v26);
        BeastRig b;
        if (v26) {
            with_images(b.r.api);
            b.r.fake.image_ok = false;  // the cache has no picture of it
        }
        fang_window(b);
        click(b, "beast.Fang");
        CHECK(image_row(shown(b)) == -1);
        CHECK(shows(shown(b), "Wolf, level 10"));
        CHECK(b.host->status(b.id) == "running");
        click(b, "tab.stable");
        click(b, "tab.beast");
        CHECK(b.r.fake.images_loaded.size() == (v26 ? 1u : 0u));  // a refused picture is not asked for again
    }
}

TEST_CASE("beastmaster: mod.json asks EMF for a portrait of every kind, the wilds pack's too (beastmaster.<id>, its template)") {
    const std::string dir = std::string(EMF_SOURCE_DIR) + "/mods/beastmaster/";
    const std::string species = slurp(std::filesystem::path(dir + "species.lua").wstring());
    std::map<std::string, std::string> kinds;  // id -> template, from species.lua's list
    const std::regex entry(R"re(\{ id = "([a-z_]+)",[^\n]*template = "([0-9a-f-]{36})")re");
    for (auto it = std::sregex_iterator(species.begin(), species.end(), entry); it != std::sregex_iterator(); ++it)
        kinds[(*it)[1]] = (*it)[2];
    REQUIRE(kinds.size() == 14u);  // wolf, boar, sabretooth, hound, rat, bear, aurochs, four snakes, the pack llama, camel and mule
    // and the wilds pack's fighting animals (species_wilds.lua: an entry spans lines)
    const std::string wilds_file = slurp(std::filesystem::path(dir + "species_wilds.lua").wstring());
    const size_t from = wilds_file.find("M.beasts = {"), to = wilds_file.find("M.kinds = {");
    REQUIRE(from != std::string::npos);
    REQUIRE(to != std::string::npos);
    const std::string wilds = wilds_file.substr(from, to - from);
    const std::regex wild_entry(R"re(\{ id = "([a-z_]+)",[^}]*?template = "([0-9a-f-]{36})")re");
    for (auto it = std::sregex_iterator(wilds.begin(), wilds.end(), wild_entry); it != std::sregex_iterator(); ++it)
        kinds[(*it)[1]] = (*it)[2];
    REQUIRE(kinds.size() == 59u);  // and 41 of the wilds pack
    std::vector<std::string> problems;
    const auto items = emf::loader::read_portrait_lists(
        {{"beastmaster", slurp(std::filesystem::path(dir + "mod.json").wstring())}}, &problems);
    CHECK(problems.empty());
    CHECK(items.size() == kinds.size());
    for (const auto& [id, tpl] : kinds) {
        CAPTURE(id);
        const auto it = std::find_if(items.begin(), items.end(),
                                     [&](const emf::loader::PortraitItem& p) { return p.key == "beastmaster." + id; });
        REQUIRE(it != items.end());
        CHECK(it->template_guid == tpl);
        CHECK(it->model_guid.empty());
        CHECK(it->frames == 24);
        CHECK(it->size == 192);
    }
}

TEST_CASE("talent (1.20): a beast's tab shows its health and damage with the Beast health and Beast damage settings") {
    BeastRig b;  // the defaults: 150 % and 125 %
    fang_window(b);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Health x1.88, damage x1.50, speed x1.00"));  // 1.25 x 1.5 and 1.20 x 1.25
}

TEST_CASE("talent: selecting a beast opens its tab with its stats and talents; Stable goes back") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});  // level 10
    fang_window(b);
    CHECK(lit(shown(b), "tab.stable"));
    CHECK(row_at(shown(b), "tab.beast") == -1);  // nothing selected: the Stable tab alone
    click(b, "beast.Fang");
    const Fake::Win& w = shown(b);
    CHECK_FALSE(lit(w, "tab.stable"));
    CHECK(text_at(w, "tab.beast") == "Fang");
    CHECK(lit(w, "tab.beast"));
    CHECK(row_at(w, "active.1") == -1);  // the slots and the list are on the Stable tab
    CHECK(row_at(w, "beast.Tusk") == -1);
    for (const char* line : {"Wolf, level 10", "Loyalty 3: 30 kills to loyalty 4", "Health x1.25, damage x1.20, speed x1.00",
                             "Out, active", "Talents: 2 points (2 left)", "Strength 0/5: +4 % damage a point",
                             "Guard 0/2: no damage for the first 3 s of a fight (5 s with 2 points), once every 30 s"})
        CHECK_MESSAGE(shows(w, line), line);
    for (const char* t : {"talent.strength", "talent.toughness", "talent.swiftness", "talent.second_wind", "talent.ambush",
                          "talent.guard"})
        CHECK_MESSAGE(!off(w, t), t);
    CHECK(off(w, "reset_talents"));  // nothing spent
    CHECK(off(w, "make_active"));    // active already
    CHECK_FALSE(off(w, "store"));
    CHECK_FALSE(off(w, "release"));
    click(b, "tab.stable");
    CHECK(lit(shown(b), "tab.stable"));
    CHECK(shows(shown(b), "Active 1/2"));
    CHECK(lit(shown(b), "beast.Fang"));  // still selected
    CHECK(text_at(shown(b), "tab.beast") == "Fang");
    click(b, "tab.beast");
    CHECK(shows(shown(b), "Out, active"));
    click(b, "tab.stable");
    click(b, "beast.Tusk");  // another beast: its tab
    CHECK(text_at(shown(b), "tab.beast") == "Tusk");
    CHECK(shows(shown(b), "Boar, level 10"));
    CHECK(shows(shown(b), "Loyalty 1: 10 kills to loyalty 2"));
    CHECK(shows(shown(b), "At home, in the stable"));
    CHECK(shows(shown(b), "Talents: no points yet"));
    CHECK(off(shown(b), "talent.strength"));
}

TEST_CASE("talent: + spends a point at once on a beast out; full or no point left turns + off; Reset talents gives every point back") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    fang_window(b);
    const double f = 1 + 2.0 / 9 * 0.2;  // loyalty 3
    click(b, "beast.Fang");
    click(b, "talent.strength");
    CHECK(shows(shown(b), "Strength 1/5: +4 % damage"));
    CHECK(shows(shown(b), "Fang: Strength 1/5, +4 % damage (1 point left)."));
    CHECK(shows(shown(b), "Talents: 2 points (1 left)"));
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * f * 1.04));
    click(b, "talent.second_wind");
    CHECK(shows(shown(b), "Second Wind 1/1: a killing blow leaves it at 20 % health, then 5 min before it works again (ready)"));
    CHECK(shows(shown(b), "Talents: 2 points (0 left)"));
    for (const char* t : {"talent.strength", "talent.second_wind", "talent.guard"}) CHECK_MESSAGE(off(shown(b), t), t);
    CHECK(b.saved().find("t 0x00000000000000aa strength:1,second_wind:1 Fang") != std::string::npos);
    CHECK_FALSE(off(shown(b), "reset_talents"));
    click(b, "reset_talents");
    CHECK(shows(shown(b), "Fang's talents are reset: 2 points to spend."));
    CHECK(shows(shown(b), "Talents: 2 points (2 left)"));
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * f));
    CHECK(off(shown(b), "reset_talents"));
    b.reply("beastmaster.loyalty Fang 10");
    b.seconds(1);
    click(b, "talent.second_wind");
    CHECK(off(shown(b), "talent.second_wind"));  // full (1/1)
    CHECK_FALSE(off(shown(b), "talent.strength"));
}

TEST_CASE("talent: a beast released on its tab, or by chat while its tab is open, leaves the Stable tab showing") {
    BeastRig b;
    fang_window(b);
    click(b, "beast.Fang");
    click(b, "release");
    CHECK(shows(shown(b), "Click Release again within 5 s to let Fang go for good."));
    click(b, "release");
    CHECK(shows(shown(b), "Fang is gone: you let it go."));
    CHECK(lit(shown(b), "tab.stable"));
    CHECK(row_at(shown(b), "tab.beast") == -1);
    CHECK(shows(shown(b), "Stable 2/8"));
    click(b, "beast.Tusk");
    REQUIRE(text_at(shown(b), "tab.beast") == "Tusk");
    b.reply("beastmaster.release Tusk");  // the host's console, at the stable
    REQUIRE(b.reply("beastmaster.release Tusk") == "Tusk is gone: you let it go.");
    b.seconds(1);  // the window is drawn again
    CHECK(lit(shown(b), "tab.stable"));
    CHECK(row_at(shown(b), "tab.beast") == -1);
    CHECK(shows(shown(b), "Stable 1/8"));
}

// ---- talents: fixes after review ----
TEST_CASE("talent: an id that stops being our beast (its faction changes) keeps no floor or speed of ours") {
    BeastRig b;
    wolf_with(b, {"second wind", "swiftness"});
    REQUIRE(floor_of(b, 1234) == 1);
    REQUIRE(speed_of(b, 1234) == doctest::Approx(1.04));
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
    a_tenth(b);  // never written on a creature that is not the players' ally, and given back at once
    CHECK(floor_of(b, 1234) == 0);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    b.seconds(2);  // the check that drops it
    CHECK(has(b.reply("beastmaster.list"), "1. Wolf - wolf, loyalty 10, at home"));
    CHECK(floor_of(b, 1234) == 0);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("talent: an id dropped because it guards someone else gets the game's minimum and speed back") {
    BeastRig b;
    wolf_with(b, {"second wind", "swiftness"});
    REQUIRE(floor_of(b, 1234) == 1);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 999;  // another entity's guard now
    b.seconds(4);
    REQUIRE(has(b.reply("beastmaster.list"), "1. Wolf - wolf, loyalty 10, at home"));
    CHECK(floor_of(b, 1234) == 0);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("talent: a beast sent home that is no longer ours (not destroyed) gets the game's minimum and speed back") {
    BeastRig b;
    wolf_with(b, {"second wind", "swiftness"});
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
    b.reply("beastmaster.dismiss Wolf");  // before any step: it is left alive
    REQUIRE_FALSE(contains(b.r.fake.destroyed, 1234));
    b.seconds(2);
    CHECK(floor_of(b, 1234) == 0);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("talent: a floor or speed the game changed meanwhile is left as the game has it when the id leaves") {
    BeastRig b;
    wolf_with(b, {"second wind", "swiftness"});
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
    live_of<ecs::Health>(b, 1234).dataStorage[1] = 7;       // the game's own values now
    live_of<ecs::Movement>(b, 1234).dataStorage[1] -= 0.4f;
    b.seconds(2);
    CHECK(floor_of(b, 1234) == 7);
    CHECK(speed_of(b, 1234) == doctest::Approx(0.6));
}

TEST_CASE("talent: Ambush is used up but strikes nothing when the first hit already killed the foe") {
    BeastRig b;
    wolf_with(b, {"ambush"});
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;  // the bite killed it
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -40));
    CHECK(b.r.fake.damages.empty());
    creature(b, 71, 0, 12, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit(1234, 71, -40));  // the same fight: it was used up
    CHECK(b.r.fake.damages.empty());
}

TEST_CASE("talent: Guard works at most once every 30 s") {
    BeastRig b;
    wolf_with(b, {"guard"});
    auto opening = [&]() {
        b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 70;
        b.r.fake.attr_adds.clear();
        deliver(b.r.fake, "HitEvent", hit(70, 1234, -30));
    };
    opening();
    CHECK(b.added(1234, EMF_ATTR_HEALTH, 30));
    CHECK(floor_of(b, 1234) == 100);
    b.seconds(12);  // a new fight (10 s quiet), 12 s after Guard last worked
    opening();
    CHECK_FALSE(b.added(1234, EMF_ATTR_HEALTH, 30));
    CHECK(floor_of(b, 1234) == 0);
    b.seconds(19);  // 31 s after Guard last worked, 19 s quiet
    opening();
    CHECK(b.added(1234, EMF_ATTR_HEALTH, 30));
    CHECK(floor_of(b, 1234) == 100);
}

// ---- threat: how much of the monsters in a fight the beasts draw ----
TEST_CASE("threat: the beast tab says how much of the monsters a beast draws") {
    BeastRig b;
    fang_window(b);  // Fang, a wolf at loyalty 3 (2 points), out
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Draws 20 % of the monsters in a fight"));
    click(b, "talent.menace");
    CHECK(shows(shown(b), "Menace 1/3: draws 10 % more of the monsters"));
    CHECK(shows(shown(b), "Draws 30 % of the monsters in a fight"));
    click(b, "talent.taunt");
    CHECK(shows(shown(b), "Taunt 1/2: roars when a monster near it hits you: the monsters within 10 m turn on it for 6 s, "
                          "every 45 s"));
    click(b, "tab.stable");
    click(b, "beast.Tusk");  // a boar: a tank
    CHECK(shows(shown(b), "Draws 50 % of the monsters in a fight"));
    b.reply("beastmaster.mode passive");
    b.seconds(1);
    CHECK(shows(shown(b), "Draws no monsters (passive mode)"));
}

namespace {
// What monster `id` goes for now (SelectedTargets.targets[0]), and whether the game may switch its target.
uint32_t pick_of(BeastRig& b, uint32_t id) { return now_of<ecs::SelectedTargets>(b, id).targets[0].targetEntityId.id; }
uint32_t root_of(BeastRig& b, uint32_t id) { return now_of<ecs::SelectedTargets>(b, id).targets[0].targetRootEntityId.id; }
bool switches(BeastRig& b, uint32_t id) { return now_of<ecs::DynamicAggro>(b, id).allowTargetSwitches; }
// The game picks `pick` for monster `id` (0: nothing).
void game_picks(BeastRig& b, uint32_t id, uint32_t pick) {
    auto& t = component<ecs::SelectedTargets>(b.r.fake, id).targets[0];
    t.targetEntityId.id = pick;
    t.targetRootEntityId.id = pick;
}
// A hostile monster (a skeleton unless `faction`) at (x, 10, z), 100 of 100, that goes for `pick` (0: nothing), its
// target switches on.
void monster(BeastRig& b, uint32_t id, double x, double z, uint32_t pick, int faction = kSkeletonFoe) {
    creature(b, id, x, z, faction);
    component<ecs::DynamicAggro>(b.r.fake, id).allowTargetSwitches = true;
    game_picks(b, id, pick);
}
// Calls player 1's beast `name` (in the collection already) as entity `id` and puts it at (x, 10, z), guarding them.
void out_at(BeastRig& b, const std::string& name, uint32_t id, double x, double z) {
    next_beast(b, id);
    REQUIRE(b.reply("beastmaster.call " + name).find("comes") != std::string::npos);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, id).guardEntityId.id = 1;
    place(b.r.fake, id, x, 10, z);
}
size_t on(BeastRig& b, std::initializer_list<uint32_t> monsters, uint32_t target) {
    size_t n = 0;
    for (uint32_t m : monsters) n += pick_of(b, m) == target;
    return n;
}
}  // namespace

TEST_CASE("threat: a monster that goes for you joins the fight and is held on a beast by its share for at least 8 s, then picks again; one left to you is never written on") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    monster(b, 70, 10, 2, 1);  // as far from you as from the boar, going for you
    b.roll(0.6);               // over your half: the boar
    b.seconds(1);              // the next look at the fights
    CHECK(pick_of(b, 70) == 1234);
    CHECK(root_of(b, 70) == 1234);
    CHECK_FALSE(switches(b, 70));
    game_picks(b, 70, 1);  // the game picks you again
    one_step(b);
    CHECK(pick_of(b, 70) == 1234);  // held, every step
    b.roll(0.4);
    b.seconds(6);
    CHECK(pick_of(b, 70) == 1234);
    b.seconds(2);  // 8 s: it picks again: you; the game's own pick, switches on
    CHECK(switches(b, 70));
    CHECK(has(b.reply("beastmaster.threat"), "70 on you"));
    game_picks(b, 70, 0);
    b.seconds(2);
    CHECK(pick_of(b, 70) == 0);  // nothing written
    CHECK(switches(b, 70));
}

TEST_CASE("pack beast: a monster is never held on the pack llama (it draws none)") {
    RollRig b;
    b.reply("beastmaster.give packllama");
    out_at(b, "Pack llama", 1234, 0, 4);
    monster(b, 70, 10, 2, 1);  // going for you, as far from you as from the llama
    b.roll(0.95);              // a roll that would give it to a beast
    b.seconds(1);
    CHECK(pick_of(b, 70) != 1234u);
    b.seconds(4);
    CHECK(pick_of(b, 70) != 1234u);
}

TEST_CASE("threat: a monster that hits your beast, or that you or your beast hit, joins the fight") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);  // the boar
    for (uint32_t m : {71u, 72u, 73u, 74u}) monster(b, m, 6, 4, 0);
    deliver(b.r.fake, "HitEvent", hit(1234, 71, -5));
    deliver(b.r.fake, "HitEvent", hit(1, 72, -5));
    deliver(b.r.fake, "HitEvent", hit(73, 1234, -5));
    deliver(b.r.fake, "HitEvent", hit(74, 2, -5));  // player 2 has no beast out
    one_step(b);
    const std::string held = b.reply("beastmaster.threat");
    CAPTURE(held);
    CHECK(has(held, "71 on Boar"));
    CHECK(has(held, "72 on you"));  // the second of a fight: 1 in 4 from 2, rounded up
    CHECK(has(held, "73 on Boar"));
    CHECK_FALSE(has(held, "74 on"));
    for (uint32_t m : {71u, 73u}) {
        CAPTURE(m);
        CHECK(pick_of(b, m) == 1234);
        CHECK_FALSE(switches(b, m));
    }
    CHECK(pick_of(b, 74) == 0);
    CHECK(switches(b, 74));
}

TEST_CASE("threat: shares: a tank 50 %, another beast 20 %, Menace 10 % a point; your beasts at most 90 %, of a boss at most 35 %") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.loyalty Boar 10");
    b.reply("beastmaster.loyalty Wolf 10");
    at_stable(b);
    out_at(b, "Boar", 1234, 10, 20);  // you at (0, 10, 10), the monsters at (0, 10, 20): all three 10 m from them
    out_at(b, "Wolf", 1235, -10, 20);
    place(b.r.fake, 1, 0, 10, 10);
    uint32_t next = 70;
    auto pick_at = [&](double roll, bool boss = false) {
        const uint32_t m = next++;
        monster(b, m, 0, 20, 1);
        if (boss) component<ecs::Boss>(b.r.fake, m);
        b.roll(roll);
        b.seconds(1);
        const uint32_t got = pick_of(b, m);
        b.r.fake.attrs[{m, EMF_ATTR_HEALTH}] = 0;  // it falls: the next one fights alone
        b.seconds(1);
        return got;
    };
    // the boar 50 %, the wolf 20 %: you 30 %
    CHECK(pick_at(0.29) == 1u);
    CHECK(pick_at(0.31) == 1234u);
    CHECK(pick_at(0.79) == 1234u);
    CHECK(pick_at(0.81) == 1235u);
    place(b.r.fake, 1, 0, 10, 0);  // to the stable: Menace 3 on both (80 % and 50 %: 130 %, at most 90 %)
    for (int i = 0; i < 3; ++i) {
        REQUIRE(b.reply("beastmaster.talent Boar menace").rfind("Boar: ", 0) == 0);
        REQUIRE(b.reply("beastmaster.talent Wolf menace").rfind("Wolf: ", 0) == 0);
    }
    place(b.r.fake, 1, 0, 10, 10);
    CHECK(pick_at(0.09) == 1u);
    CHECK(pick_at(0.11) == 1234u);  // 90 % x 80/130 = 55.4 %
    CHECK(pick_at(0.64) == 1234u);
    CHECK(pick_at(0.66) == 1235u);
    // a boss: your beasts 35 % at most
    CHECK(pick_at(0.64, true) == 1u);
    CHECK(pick_at(0.66, true) == 1234u);  // 35 % x 80/130 = 21.5 %
    CHECK(pick_at(0.87, true) == 1235u);
}

TEST_CASE("threat: at least 1 in 4 monsters of a fight stays on you, rounded up from 2 monsters; a single one can go to a beast") {
    RollRig b({{"tank_share_pct", "90"}});
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);  // every pick by share: the boar
    monster(b, 70, 6, 4, 1);
    b.seconds(1);
    CHECK(pick_of(b, 70) == 1234);  // alone: by share
    monster(b, 71, 7, 4, 1);
    b.seconds(1);
    CHECK(on(b, {70, 71}, 1) == 1u);  // 2 monsters: 1 on you
    for (int i = 0; i < 2; ++i) monster(b, 72 + i, 8.0 + i, 4, 1);
    b.seconds(1);
    CHECK(on(b, {70, 71, 72, 73}, 1) == 1u);
    CHECK(on(b, {70, 71, 72, 73}, 1234) == 3u);
    monster(b, 74, -6, 4, 1);
    b.seconds(1);
    CHECK(on(b, {70, 71, 72, 73, 74}, 1) == 2u);  // 5: 2 on you
    for (int i = 0; i < 3; ++i) monster(b, 75 + i, -7.0 - i, 4, 1);
    b.seconds(1);
    CHECK(on(b, {70, 71, 72, 73, 74, 75, 76, 77}, 1) == 2u);
    monster(b, 80, 6, -4, 1);
    b.seconds(1);
    CHECK(on(b, {70, 71, 72, 73, 74, 75, 76, 77, 80}, 1) == 3u);  // 9: 3 on you
}

TEST_CASE("threat: a monster picks again at once when its beast is sent home or falls, and when it is out of its reach; with no beast left it gets its own pick back") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.give wolf");
    out_at(b, "Boar", 1234, 0, 4);
    out_at(b, "Wolf", 1235, 0, -4);
    monster(b, 70, 10, 0, 1);
    b.roll(0.99);  // the last: the wolf, then the boar
    b.seconds(1);
    REQUIRE(pick_of(b, 70) == 1235);
    b.reply("beastmaster.dismiss Wolf");  // sent home
    one_step(b);
    CHECK(pick_of(b, 70) == 1234);
    place(b.r.fake, 1234, 0, 10, 40);  // the boar 40 m from the monster: out of its reach
    a_tenth(b);
    CHECK(switches(b, 70));  // no beast in reach: the game's own pick
    game_picks(b, 70, 1);
    b.seconds(2);
    CHECK(pick_of(b, 70) == 1);
    CHECK(switches(b, 70));
    place(b.r.fake, 1234, 0, 10, 4);  // back
    b.seconds(1);
    REQUIRE(pick_of(b, 70) == 1234);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));  // it falls
    one_step(b);
    CHECK(switches(b, 70));
}

TEST_CASE("threat: never on a monster not in the fight, a player-side creature, in passive mode or with the setting off; a monster tamed meanwhile gets its own pick back") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);  // a pick would be the boar
    monster(b, 80, 8, 0, 0);               // not fighting
    monster(b, 81, 6, 0, 1, kPlayerAlly);  // on the players' side
    monster(b, 82, 25, 0, 2);              // fighting player 2, who has no beast out
    b.seconds(2);
    for (uint32_t m : {80u, 81u, 82u}) {
        CAPTURE(m);
        CHECK(switches(b, m));
    }
    CHECK(pick_of(b, 80) == 0);
    CHECK(pick_of(b, 81) == 1);
    CHECK(pick_of(b, 82) == 2);
    monster(b, 70, 6, 4, 1);
    b.seconds(1);
    REQUIRE(pick_of(b, 70) == 1234);
    component<ecs::Faction>(b.r.fake, 70).faction = static_cast<emf::gen::FactionType>(kPlayerAlly);  // tamed
    one_step(b);
    CHECK(switches(b, 70));
    CHECK(pick_of(b, 70) == 0);  // our pick does not stay on it
    game_picks(b, 70, 0);
    b.seconds(2);
    CHECK(pick_of(b, 70) == 0);
    monster(b, 71, 6, 4, 1);
    b.seconds(1);
    REQUIRE(pick_of(b, 71) == 1234);
    b.reply("beastmaster.mode passive");
    one_step(b);
    CHECK(switches(b, 71));
    monster(b, 72, 6, 4, 1);
    b.seconds(2);
    CHECK(pick_of(b, 72) == 1);
    CHECK(switches(b, 72));
    b.reply("beastmaster.mode defending");
    monster(b, 73, 6, 4, 1);
    b.seconds(1);
    REQUIRE(pick_of(b, 73) == 1234);
    b.r.fake.settings["beastmaster.threat"] = "false";
    one_step(b);
    CHECK(switches(b, 73));
    monster(b, 74, 6, 4, 1);
    b.seconds(2);
    CHECK(pick_of(b, 74) == 1);
    CHECK(switches(b, 74));
}

// A creature the game keeps pacified (the game's Beastmaster skill on Vukah) is no foe: the beasts never draw it into
// the fight, not even when it hits their player, and one held that becomes pacified is let go.
TEST_CASE("threat: a monster held on a beast is let go at the step it is calmed for a taming, its pick cleared for good") {
    for (int phase = 0; phase < 7; ++phase) {
        CAPTURE(phase);
        RollRig b;
        b.reply("beastmaster.give boar");
        out_at(b, "Boar", 1234, 0, 8);
        b.roll(0.99);
        b.beast(70, kWolfGraph, 0, 5, kWildBeast, 20, 100);

        component<ecs::DynamicAggro>(b.r.fake, 70).allowTargetSwitches = true;
        game_picks(b, 70, 1);
        b.steps(120 + phase);
        REQUIRE(pick_of(b, 70) == 1234);
        b.look(1, 0, 10.5, 0, 0);
        const std::string tame = b.reply("beastmaster.tame");
        CAPTURE(tame);
        REQUIRE(says(tame, "Taming"));
        for (int i = 0; i < 12; ++i) {
            CHECK(pick_of(b, 70) == 0);
            CHECK(switches(b, 70));
            b.steps(1);
        }
    }
}

TEST_CASE("threat: a monster that turns out to be a boss while it is held keeps its target in an attack") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);
    monster(b, 70, 6, 4, 1);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 70).state = emf::gen::enemy01::State::Combat;
    b.steps(120);
    REQUIRE(pick_of(b, 70) == 1234);
    component<ecs::Boss>(b.r.fake, 70);  // read a moment after it was held
    b.steps(12);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 70).state = emf::gen::enemy01::State::ControlledByAttack;
    live_of<ecs::SelectedTargets>(b, 70).targets[0].targetEntityId.id = 1;
    b.steps(12);
    CHECK(pick_of(b, 70) == 1);
}

TEST_CASE("threat (1.20): a pacified monster is never drawn to the beasts, even after hitting their player; one held that becomes pacified gets its own pick back") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);  // a pick would be the boar
    monster(b, 75, 6, 4, 1);
    pacify(b, 75, true);
    b.seconds(2);
    CHECK(pick_of(b, 75) == 1);  // left to the game
    CHECK(switches(b, 75));
    deliver(b.r.fake, "HitEvent", hit_event(75, 1));  // it hits the player beside the boar anyway
    one_step(b);
    CHECK(pick_of(b, 75) == 1);
    CHECK(switches(b, 75));
    monster(b, 76, 6, 4, 1);
    b.seconds(1);
    REQUIRE(pick_of(b, 76) == 1234);
    REQUIRE_FALSE(switches(b, 76));
    pacify(b, 76, true);  // the game makes its peace
    one_step(b);
    CHECK(switches(b, 76));  // let go
    game_picks(b, 76, 1);
    b.seconds(2);
    CHECK(pick_of(b, 76) == 1);
}

// ---- Taunt ----
namespace {
// Player 1's beasts `names` (given now) at loyalty 10 with Taunt spent `points` times, at a stable.
void taunters(BeastRig& b, std::initializer_list<const char*> kinds, int points = 1) {
    for (const char* k : kinds) b.reply(std::string("beastmaster.give ") + k);
    for (const char* name : {"Wolf", "Boar"}) b.reply(std::string("beastmaster.loyalty ") + name + " 10");
    at_stable(b);
    for (const char* k : kinds) {
        std::string name = k;
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
        for (int i = 0; i < points; ++i) REQUIRE(b.reply("beastmaster.talent " + name + " taunt").rfind(name + ": ", 0) == 0);
    }
}
}  // namespace

TEST_CASE("threat: Taunt: a monster hitting you within 10 m of the beast makes it roar: the fight's monsters within 10 m turn on it for 6 s; 45 s before it roars again, 30 s with 2 points") {
    RollRig b;
    taunters(b, {"wolf"});
    out_at(b, "Wolf", 1234, 0, 4);
    b.roll(0.0);                // every pick by share: you
    monster(b, 70, 3, 4, 1);    // 3 m from the wolf
    monster(b, 71, -4, 4, 1);   // 4 m from it
    monster(b, 72, 0, 10, 0);   // 6 m from it, not in the fight
    monster(b, 73, 0, -16, 1);  // 20 m from it
    b.seconds(1);
    REQUIRE(pick_of(b, 70) == 1);
    REQUIRE(pick_of(b, 71) == 1);
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));
    CHECK(notes_with(b.r.fake, "Wolf roars: the monsters turn on it.") == 1);
    one_step(b);
    CHECK(pick_of(b, 70) == 1234);
    CHECK(pick_of(b, 71) == 1234);
    CHECK(pick_of(b, 72) == 0);
    CHECK(switches(b, 72));
    CHECK(pick_of(b, 73) == 1);
    b.seconds(5);
    CHECK(pick_of(b, 70) == 1234);  // over the shares (they pick you)
    CHECK_FALSE(switches(b, 70));
    b.seconds(2);                   // 6 s: they pick as usual: you, the game's own pick
    CHECK(switches(b, 70));
    b.seconds(3);
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));  // 10 s after the roar
    CHECK(notes_with(b.r.fake, "Wolf roars") == 1);
    b.seconds(36);
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));  // 46 s after it
    CHECK(notes_with(b.r.fake, "Wolf roars") == 2);
    REQUIRE(b.reply("beastmaster.talent Wolf taunt").rfind("Wolf: Taunt 2/2", 0) == 0);
    b.seconds(20);
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));
    CHECK(notes_with(b.r.fake, "Wolf roars") == 2);
    b.seconds(11);  // 31 s after the last roar
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));
    CHECK(notes_with(b.r.fake, "Wolf roars") == 3);
}

TEST_CASE("threat: only the nearest ready beast roars; a beast too far does not and keeps its cooldown; none in passive mode") {
    RollRig b({{"call_cooldown_s", "0"}});
    taunters(b, {"wolf", "boar"});
    out_at(b, "Wolf", 1234, 0, 4);
    out_at(b, "Boar", 1235, 0, -8);
    b.roll(0.0);
    monster(b, 69, 25, 0, 1);  // more than 10 m from both
    monster(b, 70, 3, 6, 1);   // 4 m from the wolf, 14 m from the boar
    monster(b, 71, 0, -1, 1);  // 5 m from the wolf, 7 m from the boar
    monster(b, 72, 0, -5, 1);  // 9 m from the wolf, 3 m from the boar
    b.seconds(1);
    deliver(b.r.fake, "HitEvent", hit(69, 1, -10));
    CHECK(notes_with(b.r.fake, "roars") == 0);       // too far: neither roars, both stay ready
    deliver(b.r.fake, "HitEvent", hit(71, 1, -10));  // both ready and in reach: the nearer
    CHECK(notes_with(b.r.fake, "Wolf roars") == 1);
    CHECK(notes_with(b.r.fake, "Boar roars") == 0);
    deliver(b.r.fake, "HitEvent", hit(72, 1, -10));  // the wolf waits: the boar is the nearest ready one
    CHECK(notes_with(b.r.fake, "Wolf roars") == 1);
    CHECK(notes_with(b.r.fake, "Boar roars") == 1);
    one_step(b);
    CHECK(pick_of(b, 70) == 1234);  // the wolf's roar only
    CHECK(pick_of(b, 71) == 1235);  // the boar's roar came later
    CHECK(pick_of(b, 72) == 1235);
    b.seconds(46);
    b.reply("beastmaster.mode passive");
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));
    CHECK(notes_with(b.r.fake, "roars") == 2);
}

TEST_CASE("threat: a boss in the middle of an attack keeps its target until the attack ends (a roar, a join), then turns") {
    RollRig b;
    taunters(b, {"wolf"});
    out_at(b, "Wolf", 1234, 0, 4);
    b.roll(0.0);
    monster(b, 75, 2, 4, 1);
    component<ecs::Boss>(b.r.fake, 75);
    auto& attacking = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 75);
    attacking.state = emf::gen::enemy01::State::ControlledByAttack;
    monster(b, 76, -2, 4, 1);
    component<ecs::Boss>(b.r.fake, 76);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 76).state = emf::gen::enemy01::State::Combat;
    b.seconds(1);
    deliver(b.r.fake, "HitEvent", hit(75, 1, -10));
    CHECK(notes_with(b.r.fake, "Wolf roars") == 1);
    one_step(b);
    CHECK(pick_of(b, 75) == 1);     // mid-attack: it keeps you for now
    CHECK(pick_of(b, 76) == 1234);  // the other boss turns
    b.seconds(2);
    CHECK(pick_of(b, 75) == 1);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 75).state = emf::gen::enemy01::State::Combat;  // the attack ends
    one_step(b);
    CHECK(pick_of(b, 75) == 1234);  // within the roar's 6 s
    b.r.fake.attrs[{75, EMF_ATTR_HEALTH}] = 0;
    b.r.fake.attrs[{76, EMF_ATTR_HEALTH}] = 0;
    b.seconds(1);
    monster(b, 77, 0, 8, 1);  // a boss joins mid-attack, picked for the wolf
    component<ecs::Boss>(b.r.fake, 77);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 77).state = emf::gen::enemy01::State::ControlledByAttack;
    b.roll(0.99);
    b.seconds(1);
    CHECK(has(b.reply("beastmaster.threat"), "77 on Wolf"));
    CHECK(pick_of(b, 77) == 1);
    CHECK(switches(b, 77));
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 77).state = emf::gen::enemy01::State::Combat;
    one_step(b);
    CHECK(pick_of(b, 77) == 1234);
}

TEST_CASE("threat: a roar that turns no monster says nothing and keeps the cooldown") {
    RollRig b;
    taunters(b, {"wolf"});
    out_at(b, "Wolf", 1234, 0, 4);
    b.roll(0.0);
    creature(b, 79, 2, 4, kSkeletonFoe);  // a monster whose target cannot be held
    b.seconds(1);
    deliver(b.r.fake, "HitEvent", hit(79, 1, -10));
    CHECK(notes_with(b.r.fake, "roars") == 0);
    monster(b, 70, 2, 5, 1);
    b.seconds(1);
    deliver(b.r.fake, "HitEvent", hit(70, 1, -10));
    CHECK(notes_with(b.r.fake, "Wolf roars: the monsters turn on it.") == 1);
}

TEST_CASE("threat: monsters of your fight are let go as soon as your last beast is out of the world") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.0);  // you
    monster(b, 70, 10, 2, 1);
    b.seconds(1);
    REQUIRE(has(b.reply("beastmaster.threat"), "70 on you"));
    CHECK(switches(b, 70));  // left to you: never written on
    b.reply("beastmaster.dismiss Boar");
    one_step(b);
    CHECK(b.reply("beastmaster.threat") == "No monster is held.");
}

// ---- threat: after review ----
TEST_CASE("threat: a monster with no hit to or from your side for twice the hold (16 s) is let go; a fight that goes on keeps it") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);
    monster(b, 70, 6, 4, 1);
    monster(b, 71, 7, 4, 1);
    b.roll(0.99);
    b.seconds(1);
    REQUIRE(has(b.reply("beastmaster.threat"), "70 on Boar"));
    REQUIRE_FALSE(switches(b, 70));
    for (int i = 0; i < 3; ++i) {
        b.seconds(5);
        deliver(b.r.fake, "HitEvent", hit(1234, 71, -5));  // the boar keeps biting 71
    }
    b.seconds(1);   // 16 s
    CHECK_FALSE(switches(b, 70));
    a_tenth(b);    // over 16 s without a hit
    CHECK(switches(b, 70));
    CHECK_FALSE(has(b.reply("beastmaster.threat"), "70 on"));
    CHECK(has(b.reply("beastmaster.threat"), "71 on"));
    game_picks(b, 70, 0);  // the game picks something else
    b.seconds(2);
    CHECK(pick_of(b, 70) == 0);
}

TEST_CASE("threat: a monster that goes home, flees or idles is let go at once, and taken again only when it fights again") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);
    monster(b, 70, 6, 4, 1);
    auto& ai = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 70);
    ai.state = emf::gen::enemy01::State::Combat;
    b.seconds(1);
    REQUIRE_FALSE(switches(b, 70));
    using S = emf::gen::enemy01::State;
    for (S st : {S::Idle, S::ReturnHome, S::FleeHome, S::WaitAtHome, S::Flee}) {
        CAPTURE(static_cast<int>(st));
        live_of<ecs::DynamicEnemy01BehaviorState>(b, 70).state = st;
        one_step(b);
        CHECK(switches(b, 70));
        b.seconds(2);  // its pick is still the boar, but it is not fighting
        CHECK(switches(b, 70));
        live_of<ecs::DynamicEnemy01BehaviorState>(b, 70).state = S::Combat;
        b.seconds(1);
        CHECK_FALSE(switches(b, 70));
    }
}

TEST_CASE("threat: the cap holds after closeness: a boss with your bear 2 m from it and you 15 m away goes to the beasts 35 % of the time") {
    RollRig b;
    b.reply("beastmaster.give bear");
    out_at(b, "Bear", 1234, 0, 13);
    uint32_t next = 70;
    auto pick_at = [&](double roll) {
        const uint32_t m = next++;
        monster(b, m, 0, 15, 1);
        component<ecs::Boss>(b.r.fake, m);
        b.roll(roll);
        b.seconds(1);
        const uint32_t got = pick_of(b, m);
        b.r.fake.attrs[{m, EMF_ATTR_HEALTH}] = 0;
        b.seconds(1);
        return got;
    };
    CHECK(pick_at(0.64) == 1u);
    CHECK(pick_at(0.66) == 1234u);
}

TEST_CASE("threat: a monster that goes for another player or their beast is not taken into your fight") {
    RollRig b({{"call_cooldown_s", "0"}});
    write(b.data, "b 0x00000000000000bb wolf 0 1 Grey\n");  // player 2's wolf, out
    b.r.fake.session = 2;
    fire_load(1);
    next_beast(b, 1234);
    b.seconds(2);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 2;
    REQUIRE(has(b.reply("beastmaster.list", 2, 0xBB), "1. Grey - wolf, loyalty 1, out"));
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1235, 0, 4);
    b.roll(0.99);
    monster(b, 70, -6, 4, 1234);  // going for player 2's wolf
    monster(b, 71, -6, 5, 2);     // going for player 2
    monster(b, 72, -6, 6, 0);     // going for nothing
    for (uint32_t m : {70u, 71u, 72u}) deliver(b.r.fake, "HitEvent", hit(1235, m, -5));  // your boar bites them all
    one_step(b);
    const std::string held = b.reply("beastmaster.threat");
    CAPTURE(held);
    CHECK_FALSE(has(held, "70 on"));
    CHECK_FALSE(has(held, "71 on"));
    CHECK(has(held, "72 on Boar"));
    CHECK(pick_of(b, 70) != 1235u);
    CHECK(pick_of(b, 71) != 1235u);
}

TEST_CASE("threat: with no share for the beasts (both share settings 0) Beastmaster picks nothing") {
    RollRig b({{"tank_share_pct", "0"}, {"damage_share_pct", "0"}});
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);
    monster(b, 70, 6, 4, 1);
    b.seconds(2);
    CHECK(b.reply("beastmaster.threat") == "No monster is held.");
    CHECK(switches(b, 70));
}

// ---- the stable's E prompt (EMF API v25, Lua 1.14) ----
namespace {
size_t offers_on(BeastRig& b, uint32_t id) {
    size_t n = 0;
    for (const auto& o : b.r.fake.offers) n += o.entity == id;
    return n;
}
const Fake::Off* last_offer(BeastRig& b, uint32_t id) {
    for (auto it = b.r.fake.offers.rbegin(); it != b.r.fake.offers.rend(); ++it)
        if (it->entity == id) return &*it;
    return nullptr;
}
}  // namespace

TEST_CASE("stable: every stable gets the game's E Open prompt on its server entity, again at every search; one taken down loses it") {
    BeastRig b;
    with_offers(b.r.api);  // a v25 core
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);
    b.seconds(32);  // the next search
    REQUIRE(offers_on(b, 950) == 1u);
    const Fake::Off* o = last_offer(b, 950);
    CHECK(o->o.verb == EMF_VERB_OPEN);
    CHECK(o->text.empty());
    CHECK(o->world == kServer);
    CHECK(offers_on(b, 900) == 0u);
    b.seconds(30);
    CHECK(offers_on(b, 950) == 2u);  // again at the next search (the game may have dropped it)
    CHECK(b.r.fake.offers_removed.empty());
    remove_entity(b.r.fake, 950);  // taken down
    b.seconds(31);
    CHECK(contains(b.r.fake.offers_removed, 950));
}

TEST_CASE("stable: a bed only the host's client world shows gets its prompt on the server entity at its place") {
    BeastRig b;
    with_offers(b.r.api);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 951, 10, 10, 0, nullptr);  // the bed on the server world: no render model there
    const auto model = guid_bytes(kStableModel);
    auto step_both = [&](int secs) {
        for (int i = 0; i < secs * 60; ++i) {
            place(b.r.fake, 950, 10, 10, 0);  // the client world's entity of the same bed, with its model
            b.r.fake.templates[{ecs::ModelResource::kHash, 950}] = model;
            add_entity(b.r.fake, 950);
            b.host->tick(kClient);
            remove_entity(b.r.fake, 950);
            b.r.fake.templates.erase({ecs::ModelResource::kHash, 950});
            b.r.fake.tick += 1;
            b.host->tick(kServer);
        }
    };
    step_both(40);
    REQUIRE(has(b.reply("beastmaster.stable list"), "1. Animal bed at 10, 10, 0"));
    CHECK(offers_on(b, 951) >= 1u);
    CHECK(offers_on(b, 950) == 0u);  // never the client world's id
}

TEST_CASE("stable: a marked prop gets its prompt at once, loses it when unmarked, and gets it back after a reload") {
    BeastRig b;
    with_offers(b.r.api);
    at_stable(b);  // prop 960 marked
    CHECK(offers_on(b, 960) == 1u);
    b.r.fake.session = 2;  // the world loads again: the mark is found by its place
    fire_load(1);
    b.seconds(1);
    CHECK(offers_on(b, 960) == 2u);
    REQUIRE(b.reply("beastmaster.stable unmark").rfind("Unmarked", 0) == 0);
    CHECK(contains(b.r.fake.offers_removed, 960));
}

namespace {
bool told(BeastRig& b, uint32_t player, const std::string& part) {
    for (const auto& [p, text] : b.r.fake.tells)
        if (p == player && text.find(part) != std::string::npos) return true;
    return false;
}
}  // namespace

TEST_CASE("stable: E Open at a stable opens the Beasts window for the host and tells a player who joined the stable's commands") {
    BeastRig b;
    with_offers(b.r.api);
    three_beasts(b);
    at_stable(b);
    Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 1, 960, o.user);  // the host presses E there
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(b.r.fake.windows.back().id == "beastmaster.stable");
    CHECK(shows(b.r.fake.windows.back(), "Stable 2/8"));
    o.cb(kServer, 2, 960, o.user);  // a player who joined
    CHECK(b.r.fake.windows.size() == 1u);
    for (const char* part : {"/beastmaster active <name or number>", "/beastmaster store", "/beastmaster release",
                             "/beastmaster talent <name or number> <talent>"})
        CHECK_MESSAGE(told(b, 2, part), part);
    b.r.api.local_player = []() -> uint32_t { return 0; };  // a dedicated server: nobody has the window
    o.cb(kServer, 1, 960, o.user);
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(told(b, 1, "/beastmaster active"));
}

namespace {
// The pack llama's bag as the game keeps it: its InventorySetup links one 8-slot inventory entity.
void bag_of(BeastRig& b, uint32_t llama, uint32_t inv) {
    auto& setup = component<ecs::InventorySetup>(b.r.fake, llama);
    setup.linksEntities[0].id = inv;
    setup.isInitialized = true;
    component<ecs::Inventory>(b.r.fake, inv);
}
void in_bag(BeastRig& b, uint32_t inv, int slot, uint32_t item, uint32_t count, uint32_t pide = 0) {
    auto& s = live_of<ecs::Inventory>(b, inv).slots[slot];  // the inventory bag_of made (component() would zero it)
    s.id.value = item;
    s.data.count = count;
    s.data.pide.id = pide;
}
}  // namespace

TEST_CASE("pack beast: the bag opens with the game's chest screen; its items are kept with the world and come back with the llama") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    with_offers(b.r.api);
    b.reply("beastmaster.give packllama");
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.pack").find("comes") != std::string::npos);  // entity 1234
    CHECK(offers_on(b, 1234) == 0u);  // not before its inventory is set up and its kept items are back
    bag_of(b, 1234, 5000);
    b.seconds(2);
    REQUIRE(offers_on(b, 1234) >= 1u);
    CHECK(last_offer(b, 1234)->o.verb == EMF_VERB_OPEN);
    CHECK(last_offer(b, 1234)->o.sequence == EMF_SEQUENCE_CHEST);
    // what its owner puts in: 7 of a material, and a sword at level 12, epic
    in_bag(b, 5000, 0, 0x111, 7);
    in_bag(b, 5000, 1, 0x222, 1, 5001);
    auto& sword = component<ecs::ItemState>(b.r.fake, 5001);
    sword.itemLevelUi = 12;
    sword.itemRarityUi = static_cast<emf::gen::ItemRarity>(3);
    b.seconds(2);
    CHECK(b.saved().find("c 0x00000000000000aa 273 7 0 0") != std::string::npos);
    CHECK(b.saved().find("c 0x00000000000000aa 546 1 12 3") != std::string::npos);
    // another player's E: told whose bag it is
    const Fake::Off* o = last_offer(b, 1234);
    o->cb(kServer, 2, 1234, o->user);
    CHECK(told(b, 2, "Only"));
    CHECK(b.reply("beastmaster.pack") == "Pack llama goes home.");
    CHECK(b.saved().find("c 0x00000000000000aa 273 7 0 0") != std::string::npos);  // kept while it is home
    // called again: once the game set up its new inventory, every stack goes back in, the sword at its level
    REQUIRE(b.reply("beastmaster.pack").find("comes") != std::string::npos);  // entity 1235
    const size_t before = b.r.fake.puts.size();
    bag_of(b, 1235, 5010);
    b.seconds(1);
    REQUIRE(b.r.fake.puts.size() == before + 2);
    const EmfItemsRequest& p1 = b.r.fake.puts[before];
    const EmfItemsRequest& p2 = b.r.fake.puts[before + 1];
    CHECK(p1.entity == 1235u);
    CHECK(p1.item == 0x111u);
    CHECK(p1.count == 7u);
    CHECK(p2.item == 0x222u);
    CHECK(p2.level == 12u);
    CHECK(p2.rarity == 3u);
    // before the game answers, its empty new bag never replaces what was kept
    b.seconds(2);
    CHECK(b.saved().find("c 0x00000000000000aa 273 7 0 0") != std::string::npos);
}

namespace {
// Player 1's pack llama out as entity 1234 with 7 of item 0x111 in its bag, kept with the world.
void llama_with_bag(BeastRig& b) {
    with_offers(b.r.api);
    b.reply("beastmaster.give packllama");
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.pack").find("comes") != std::string::npos);
    bag_of(b, 1234, 5000);
    b.seconds(2);
    in_bag(b, 5000, 0, 0x111, 7);
    b.seconds(1);
    REQUIRE(b.saved().find("c 0x00000000000000aa 273 7 0 0") != std::string::npos);
}
}  // namespace

TEST_CASE("pack beast review: a fallen llama, or its id taken by something else, never changes what its bag keeps") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    llama_with_bag(b);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // it fell; the game empties or drops what it carried
    in_bag(b, 5000, 0, 0, 0);
    b.seconds(2);
    CHECK(b.saved().find("c 0x00000000000000aa 273 7 0 0") != std::string::npos);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;  // the id is something else's now, with an inventory of its own
    in_bag(b, 5000, 0, 0x999, 3);
    b.seconds(2);
    CHECK(b.saved().find("c 0x00000000000000aa 273 7 0 0") != std::string::npos);
    CHECK(b.saved().find("2457 3") == std::string::npos);
}

TEST_CASE("pack beast review: an item that does not all go back in is given to its owner; the bag is not offered while another player is near") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    llama_with_bag(b);
    CHECK(b.reply("beastmaster.pack") == "Pack llama goes home.");
    REQUIRE(b.reply("beastmaster.pack").find("comes") != std::string::npos);  // 1235
    const size_t before = b.r.fake.puts.size();
    bag_of(b, 1235, 5010);
    b.seconds(1);
    REQUIRE(b.r.fake.puts.size() == before + 1);
    const EmfItemsRequest p = b.r.fake.puts[before];
    const size_t gives = b.r.fake.gives.size();
    p.cb(kServer, p.entity, p.item, p.count, 4, p.user);  // only 4 of 7 went in
    b.seconds(1);
    REQUIRE(b.r.fake.gives.size() == gives + 1);
    CHECK(b.r.fake.gives.back().player == 1u);
    CHECK(b.r.fake.gives.back().count == 3u);
    // the owner's bag: while player 2 stands at the llama it is not offered (the chest screen would open for them)
    b.seconds(2);
    REQUIRE(offers_on(b, 1235) >= 1u);
    place(b.r.fake, 2, 2, 10, 1);
    b.seconds(2);
    CHECK(contains(b.r.fake.offers_removed, 1235));
    const size_t offers = offers_on(b, 1235);
    place(b.r.fake, 2, 30, 10, 0);  // gone again
    b.seconds(2);
    CHECK(offers_on(b, 1235) == offers + 1);
}

TEST_CASE("pack beast review: the pack llama never takes an active slot: not with the first stable, not by Make active") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    b.reply("beastmaster.give packllama");
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.pack").find("comes") != std::string::npos);  // out first
    at_stable(b);
    b.seconds(1);
    CHECK(b.saved().find("a 0x00000000000000aa Pack llama") == std::string::npos);
    CHECK(b.saved().find("a 0x00000000000000aa Wolf") != std::string::npos);
    CHECK(b.reply("beastmaster.active Pack llama").find("slot of its own") != std::string::npos);
}

TEST_CASE("pack beast: a pack llama let go for good gives what it carried to its owner") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    with_offers(b.r.api);
    write(b.data, "b 0x00000000000000aa packllama 0 0 Pack llama\nc 0x00000000000000aa 273 7 0 0\n"
                  "c 0x00000000000000aa 546 1 12 3\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    at_stable(b);
    const size_t before = b.r.fake.puts.size();
    b.reply("beastmaster.release Pack llama");
    CHECK(b.reply("beastmaster.release Pack llama").find("is gone") != std::string::npos);
    REQUIRE(b.r.fake.puts.size() == before + 2);
    CHECK(b.r.fake.puts[before].entity == 1u);  // into its owner's inventory
    CHECK(b.r.fake.puts[before].count == 7u);
    CHECK(b.r.fake.puts[before + 1].level == 12u);
    CHECK(b.saved().find("c 0x00000000000000aa") == std::string::npos);  // nothing kept for it any more
}

TEST_CASE("stable: the E key opens the Beasts window only at a stable without the prompt") {
    BeastRig b;
    with_offers(b.r.api);
    three_beasts(b);
    at_stable(b);
    REQUIRE(offers_on(b, 960) == 1u);
    component<ecs::InteractionOfferRuntime>(b.r.fake, 960);  // the game's prompt components, as the core adds them
    press(b, kE);
    CHECK(b.r.fake.windows.empty());  // the prompt opens it (once)
    BeastRig c;  // the game refused the prompt there (the prop has an E use of its own)
    with_offers(c.r.api);
    c.r.fake.offer_ok = false;
    three_beasts(c);
    at_stable(c);
    press(c, kE);
    CHECK(c.r.fake.windows.size() == 1u);
}

// ---- the stable's prompt: after review ----
TEST_CASE("stable: the E key opens the window at a stable whose prompt the game dropped (streamed out and back), and a new search starts") {
    BeastRig b;
    with_offers(b.r.api);
    three_beasts(b);
    at_stable(b);
    component<ecs::InteractionOfferRuntime>(b.r.fake, 960);
    REQUIRE(offers_on(b, 960) == 1u);
    b.r.fake.components.erase({ecs::InteractionOfferRuntime::kHash, 960});  // the game dropped the prompt
    press(b, kE);
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(offers_on(b, 960) == 2u);  // searched again at once: offered again
    BeastRig c;  // the prompt's id names something elsewhere now
    with_offers(c.r.api);
    three_beasts(c);
    at_stable(c);
    component<ecs::InteractionOfferRuntime>(c.r.fake, 960);
    place(c.r.fake, 960, 20, 10, 20);
    press(c, kE);
    CHECK(c.r.fake.windows.size() == 1u);
}

TEST_CASE("stable: the E key opens the window at a stable whose offer EMF dropped (the prompt's parts left on it), and it is offered again") {
    BeastRig b;
    with_offers(b.r.api);
    three_beasts(b);
    at_stable(b);
    component<ecs::InteractionOfferRuntime>(b.r.fake, 960);  // the game's prompt is on it
    REQUIRE(offers_on(b, 960) == 1u);
    press(b, kE);
    REQUIRE(b.r.fake.windows.empty());  // the prompt opens it, not the key
    b.r.fake.offer_active = false;  // EMF dropped the offer; its parts stay on the entity
    press(b, kE);
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(offers_on(b, 960) == 2u);  // searched again at once: offered again (EMF takes its dropped offer back)
}

TEST_CASE("stable: an id that names something elsewhere now is not offered again, and E Open from it does nothing") {
    BeastRig b;
    with_offers(b.r.api);
    three_beasts(b);
    at_stable(b);  // prop 960 marked and offered
    REQUIRE(offers_on(b, 960) == 1u);
    const Fake::Off old = *last_offer(b, 960);
    place(b.r.fake, 960, 20, 10, 20);  // the prop streamed out; the game gave its id to something else
    old.cb(kServer, 1, 960, old.user);  // E there before the stables are offered again
    CHECK(b.r.fake.windows.empty());
    stable_prop(b, 962, 3, 10, 0, nullptr);
    b.look(1, 0, 11.5, 0, 90);  // a second mark: the stables are offered again
    REQUIRE(b.reply("beastmaster.stable mark").rfind("Marked: ", 0) == 0);
    CHECK(offers_on(b, 962) == 1u);
    CHECK(offers_on(b, 960) == 1u);  // not again on the old id
}

TEST_CASE("stable: a stable whose entity has no StaticCollider gets no prompt; the E key opens its window") {
    BeastRig b;
    with_offers(b.r.api);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);  // a bed the server world shows, without a collider
    b.r.fake.components.erase({ecs::StaticCollider::kHash, 950});
    b.seconds(32);
    REQUIRE(has(b.reply("beastmaster.stable list"), "1. Animal bed at 5, 10, 0"));
    CHECK(offers_on(b, 950) == 0u);
    BeastRig c;  // a marked prop that has a model and no collider
    with_offers(c.r.api);
    three_beasts(c);
    stable_prop(c, 963, 0, 10, 3, kStableModel);
    c.r.fake.components.erase({ecs::StaticCollider::kHash, 963});
    c.look(1, 0, 11.5, 0, 0);
    REQUIRE(c.reply("beastmaster.stable mark").rfind("Marked: ", 0) == 0);
    CHECK(offers_on(c, 963) == 0u);
    press(c, kE);
    CHECK(c.r.fake.windows.size() == 1u);
}

TEST_CASE("stable: one E press that reaches both the prompt and the key opens the window once") {
    BeastRig b;
    with_offers(b.r.api);
    three_beasts(b);
    at_stable(b);  // offered; the game's prompt not seen there yet: the key path takes it as a stable without one
    Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 1, 960, o.user);  // the prompt opens the window
    REQUIRE(b.r.fake.windows.size() == 1u);
    press(b, kE);  // the same press, on the key path
    CHECK(b.r.fake.windows.size() == 1u);
}

TEST_CASE("stable: a window from before a world load that closes late does not close the one opened since") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    b.r.fake.session = 3;  // the world loads again
    fire_load(1);
    b.seconds(1);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 2u);
    const Fake::Win first = b.r.fake.windows[0];
    EmfUiEvent e{};
    e.size = sizeof e;
    e.kind = EMF_UI_CLOSED;
    e.window = first.id.c_str();
    e.key = "";
    e.from_key = "";
    e.reason = EMF_UI_BY_CORE;
    first.cb(kServer, &e, first.user);  // the first window's close arrives now
    click(b, "beast.Tusk");             // the open window still answers
    CHECK(text_at(shown(b), "tab.beast") == "Tusk");
}

// ---- idle: while their owner stands still the beasts pass the time; they follow the moment the owner moves ----
namespace {
constexpr uint32_t kSleepBit = 1u << 21;  // EnemyFeature Sleep (DynamicEnemy01BehaviorState.enabledFeatures)
constexpr uint32_t kRotate = 1u << 5;      // EnemyFeature Rotate
constexpr uint32_t kRotateBits = kRotate | (1u << 6) | (1u << 17);  // Rotate, RotateWhileStanding, IdleTurn
using AiState = emf::gen::enemy01::State;
const ecs::DynamicEnemy01BehaviorState& ai_now(BeastRig& b, uint32_t id) {
    return now_of<ecs::DynamicEnemy01BehaviorState>(b, id);
}
// Held by the game's sleep: the Sleep state, its feature bit on and an end time (its lease; a creature whose graph has
// sleep states lies down).
bool asleep(BeastRig& b, uint32_t id) {
    const auto& ai = ai_now(b, id);
    return ai.state == AiState::Sleep && (ai.enabledFeatures & kSleepBit) != 0 && ai.sleepEndTime.value > 0;
}
// Up and free: not in the Sleep state, the bit off, no end time.
bool awake(BeastRig& b, uint32_t id) {
    const auto& ai = ai_now(b, id);
    return ai.state != AiState::Sleep && (ai.enabledFeatures & kSleepBit) == 0 && ai.sleepEndTime.value == 0;
}
// Player 1's beast `name` (in the collection) called as `id` at (x, 10, z), guarding them, in the game's Roaming.
void roaming(BeastRig& b, const std::string& name, uint32_t id, double x, double z) {
    out_at(b, name, id, x, z);
    auto& ai = live_of<ecs::DynamicEnemy01BehaviorState>(b, id);
    ai.state = AiState::Roaming;
    ai.stateChangeTime.value = 1000000000;
}
}  // namespace

TEST_CASE("idle: a wolf out lies down after its owner stands still 10 s and gets up at once when the owner moves 2 m") {
    RollRig b;
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).disabledFeatures = kSleepBit | 1u;  // the game's own off-list
    b.seconds(9);
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).state == AiState::Roaming);
    b.seconds(2);
    REQUIRE(asleep(b, 1234));
    CHECK(ai_now(b, 1234).disabledFeatures == 1u);  // not off while it sleeps
    place(b.r.fake, 1, 0.5, 10, 0);                 // a step: under 2 m from where idling began
    b.seconds(2);
    CHECK(asleep(b, 1234));
    place(b.r.fake, 1, 2.1, 10, 0);  // 2 m from it
    one_step(b);
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).state == AiState::Idle);
    CHECK(ai_now(b, 1234).disabledFeatures == (kSleepBit | 1u));  // as it was
    b.seconds(9);
    CHECK(awake(b, 1234));  // 10 s of stillness again
    b.seconds(2);
    CHECK(asleep(b, 1234));
}

TEST_CASE("idle: a hound lies down like a wolf; a sabretooth (no sleep states) with nothing to look at is left to roam, and roaming off past 15 m it drops out alone") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    b.reply("beastmaster.give hound");
    b.reply("beastmaster.give sabretooth");
    roaming(b, "Hound", 1234, 0, 4);
    roaming(b, "Sabretooth", 1235, 0, -4);
    b.seconds(11);
    CHECK(asleep(b, 1234));
    b.seconds(10);
    CHECK(awake(b, 1235));
    CHECK(ai_now(b, 1235).state == AiState::Roaming);
    place(b.r.fake, 1235, 0, 10, -17);  // it roams off to 17 m: nothing written, the hound sleeps on
    one_step(b);
    CHECK(asleep(b, 1234));
    CHECK(ai_now(b, 1235).state == AiState::Roaming);
}

TEST_CASE("idle: a bear runs the sabretooth's graph, which has no sleep states: it never settles to lie down") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);  // the roll that settles a wolf
    b.reply("beastmaster.give bear");
    roaming(b, "Bear", 1234, 0, 4);
    b.seconds(11);
    CHECK_FALSE(asleep(b, 1234));
    const std::string idle = b.reply("beastmaster.idle");
    CAPTURE(idle);
    CHECK(has(idle, "Bear "));
    CHECK_FALSE(has(idle, "settles"));
    CHECK_FALSE(has(idle, "lying down"));
}

TEST_CASE("idle: each player's beasts follow only their own stillness") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    write(b.data, "b 0x00000000000000bb wolf 0 1 Grey\n");  // player 2's wolf, out
    b.r.fake.session = 2;
    fire_load(1);
    next_beast(b, 1234);
    b.seconds(1);
    REQUIRE(has(b.reply("beastmaster.list", 2, 0xBB), "1. Grey - wolf, loyalty 1, out"));
    auto& grey = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234);
    grey.guardEntityId.id = 2;
    grey.state = AiState::Roaming;
    place(b.r.fake, 1234, 30, 10, 4);
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1235, 0, 4);
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    REQUIRE(asleep(b, 1235));
    place(b.r.fake, 2, 33, 10, 0);  // player 2 moves on
    one_step(b);
    CHECK(awake(b, 1234));
    CHECK(asleep(b, 1235));
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    remove_entity(b.r.fake, 2);  // player 2 leaves
    b.seconds(2);
    CHECK(contains(b.r.fake.destroyed, 1234));  // out of the world while away
    CHECK(asleep(b, 1235));
}

TEST_CASE("idle: a hit wakes the beasts at once; idling waits 10 s after the last hit to or from the owner or a beast, and while the threat share holds a monster for them") {
    RollRig b({{"idle_s", "5"}});
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    b.seconds(7);
    REQUIRE(asleep(b, 1234));
    creature(b, 70, 0, 20, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -5));  // a monster bites the wolf
    CHECK(awake(b, 1234));                             // in the event, before any step
    b.seconds(8);
    CHECK(awake(b, 1234));  // 10 s quiet first (idle_s is 5)
    b.seconds(3);
    REQUIRE(asleep(b, 1234));
    deliver(b.r.fake, "HitEvent", hit(1, 70, -5));  // the owner hits a monster
    CHECK(awake(b, 1234));
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    deliver(b.r.fake, "HitEvent", hit(0, 1, -5));        // a fall: no one's hit
    deliver(b.r.fake, "HitEvent", hit(1234, 1234, -5));  // its own
    CHECK(asleep(b, 1234));
    monster(b, 71, 10, 2, 1);  // a monster goes for the owner: the threat share holds it (on the owner, roll 0)
    b.seconds(2);
    REQUIRE(has(b.reply("beastmaster.threat"), "71 on you"));
    CHECK(awake(b, 1234));
    b.seconds(12);
    CHECK(awake(b, 1234));  // held still
    b.r.fake.attrs[{71, EMF_ATTR_HEALTH}] = 0;  // it falls: let go
    b.seconds(2);
    CHECK(asleep(b, 1234));
}

TEST_CASE("idle: Attack, dismiss and call wake every beast of that owner at once; idling starts anew after idle_s") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    roaming(b, "Wolf 2", 1235, 0, -4);
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    REQUIRE(asleep(b, 1235));
    b.reply("beastmaster.dismiss Wolf 2");
    CHECK(awake(b, 1234));
    b.seconds(9);
    CHECK(awake(b, 1234));
    b.seconds(2);
    REQUIRE(asleep(b, 1234));
    roaming(b, "Wolf 2", 1236, 0, -4);  // called again
    CHECK(awake(b, 1234));
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    REQUIRE(asleep(b, 1236));
    creature(b, 70, 0, 8, kSkeletonFoe);
    b.look(1, 0, 10.5, 0, 0);  // the owner looks at it
    REQUIRE(has(b.reply("beastmaster.attack"), "Your beasts attack (2)"));
    CHECK(awake(b, 1234));
    CHECK(awake(b, 1236));
    b.seconds(15);
    CHECK(awake(b, 1234));  // Attack's order holds 20 s
    CHECK(awake(b, 1236));
}

TEST_CASE("idle: building or the idle setting off end it; a beast not guarding its owner or farther than 15 m takes no part, and one that goes farther drops out alone") {
    RollRig b({{"call_cooldown_s", "0"}, {"make_room", "false"}});
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).guardEntityId.id = 0;  // not following its owner yet
    b.seconds(11);
    CHECK(awake(b, 1234));
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).guardEntityId.id = 1;
    b.seconds(1);
    REQUIRE(asleep(b, 1234));
    building(b.r.fake, 1, true);  // the owner holds something to build (make_room off: the beasts stay)
    a_tenth(b);
    CHECK(awake(b, 1234));
    b.seconds(15);
    CHECK(awake(b, 1234));
    building(b.r.fake, 1, false);
    b.r.fake.settings["beastmaster.idle"] = "false";
    b.seconds(15);
    CHECK(awake(b, 1234));
    b.r.fake.settings["beastmaster.idle"] = "1";
    b.seconds(1);
    REQUIRE(asleep(b, 1234));
    b.r.fake.settings["beastmaster.idle"] = "false";
    a_tenth(b);
    CHECK(awake(b, 1234));
    b.r.fake.settings["beastmaster.idle"] = "1";
    roaming(b, "Wolf 2", 1235, 0, -16);  // 16 m from the owner
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    CHECK(awake(b, 1235));
    CHECK(ai_now(b, 1235).state == AiState::Idle);  // this far its stroll ends: it is to follow
    place(b.r.fake, 1235, 0, 10, -4);  // it comes within 15 m
    a_tenth(b);
    REQUIRE(asleep(b, 1235));
    place(b.r.fake, 1234, 0, 10, 16);  // the first wolf is 16 m away now: it alone gets up
    a_tenth(b);
    CHECK(awake(b, 1234));
    CHECK(asleep(b, 1235));
    place(b.r.fake, 1234, 0, 10, 5);  // back within 15 m: it takes part again
    a_tenth(b);
    CHECK(asleep(b, 1234));
}

namespace {
// A campfire or a fireplace at (x, 10, z): a ComfortProvider of category Hearth.
void fire_at(BeastRig& b, uint32_t id, double x, double z) {
    place(b.r.fake, id, x, 10, z);
    component<ecs::ComfortProvider>(b.r.fake, id).category = emf::gen::ecs::ComfortCategory::Hearth;
    add_entity(b.r.fake, id);
}
// A villager at (x, 10, z): the ActiveNpcState template half.
void villager_at(BeastRig& b, uint32_t id, double x, double z) {
    place(b.r.fake, id, x, 10, z);
    b.r.fake.templates[{ecs::ActiveNpcState::kHash, id}] = std::vector<uint8_t>(ecs::ActiveNpcState::kSize, 0);
    add_entity(b.r.fake, id);
}
// The game's teleports asked for entity `id` (a turn in place is one with a yaw).
std::vector<EmfTeleport> turns_of(BeastRig& b, uint32_t id) {
    std::vector<EmfTeleport> out;
    for (const auto& t : b.r.fake.teleports)
        if (t.entity == id) out.push_back(t);
    return out;
}
}  // namespace

TEST_CASE("idle: by the fire: a beast turns to face a fire within 15 m (a teleport in place with a yaw) and stays put; a wolf lies down facing it") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.6);  // by the fire
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.give wolf");
    fire_at(b, 900, 4, 4);        // a campfire 4 m east of the boar
    flame_altar(b, 901, 0, -8);   // a flame altar 4 m south of the wolf
    roaming(b, "Boar", 1234, 0, 4);
    roaming(b, "Wolf", 1235, 0, -4);
    b.seconds(11);
    const auto boar = turns_of(b, 1234);
    REQUIRE(boar.size() == 1u);
    CHECK(boar[0].x == doctest::Approx(0.0));  // where it stands
    CHECK(boar[0].y == doctest::Approx(10.0));
    CHECK(boar[0].z == doctest::Approx(4.0));
    CHECK((boar[0].flags & EMF_TELEPORT_FACE_YAW) != 0u);
    CHECK((boar[0].flags & EMF_TELEPORT_FIND_GROUND) == 0u);
    CHECK(boar[0].yaw_deg == doctest::Approx(90.0));  // +x
    CHECK(asleep(b, 1234));  // held in the Sleep state (a boar's graph has no sleep states: it stands there)
    const auto wolf = turns_of(b, 1235);
    REQUIRE(wolf.size() == 1u);
    CHECK(std::abs(wolf[0].yaw_deg) == doctest::Approx(180.0));  // -z
    CHECK(asleep(b, 1235));
}

TEST_CASE("idle: watching: a beast turns to a villager within 15 m and stays put; a sleeper lies down facing them") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.6);  // watching
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.give wolf");
    villager_at(b, 902, -3, 4);  // 3 m west of the boar
    roaming(b, "Boar", 1234, 0, 4);
    roaming(b, "Wolf", 1235, 0, -4);
    b.seconds(11);
    const auto boar = turns_of(b, 1234);
    REQUIRE(boar.size() == 1u);
    CHECK(boar[0].yaw_deg == doctest::Approx(-90.0));  // -x
    CHECK(asleep(b, 1234));
    const auto wolf = turns_of(b, 1235);
    REQUIRE(wolf.size() == 1u);
    CHECK(wolf[0].yaw_deg == doctest::Approx(std::atan2(-3.0, 8.0) * 180.0 / 3.14159265358979));
    CHECK(asleep(b, 1235));
}

TEST_CASE("idle: in a big world the fires of earlier searches are still known, and a new one is found") {
    RollRig b({{"call_cooldown_s", "0"}});
    for (uint32_t i = 0; i < 9000; ++i) b.r.fake.entities.push_back(100000 + i);
    b.roll(0.6);  // by the fire
    b.reply("beastmaster.give boar");
    fire_at(b, 900, 4, 4);
    roaming(b, "Boar", 1234, 0, 4);
    b.steps(200 * 60);  // six searches
    CHECK(says(b.reply("beastmaster.idle"), "Boar sits by the fire"));
    remove_entity(b.r.fake, 900);
    fire_at(b, 901, 0, 8);
    b.r.fake.teleports.clear();
    b.steps(100 * 60);
    CHECK(says(b.reply("beastmaster.idle"), "Boar sits by the fire"));
    const auto turns = turns_of(b, 1234);
    REQUIRE_FALSE(turns.empty());
    CHECK(std::abs(turns.back().yaw_deg) < 1);  // +z: the new one
}

TEST_CASE("idle: at 10 steps a second a big world's fires are known when the first beasts settle") {
    RollRig b({{"call_cooldown_s", "0"}});
    for (uint32_t i = 0; i < 30000; ++i) b.r.fake.entities.push_back(100000 + i);
    b.roll(0.6);  // by the fire
    b.reply("beastmaster.give boar");
    fire_at(b, 900, 4, 4);  // the last of the list
    roaming(b, "Boar", 1234, 0, 4);
    b.steps(140, 6);  // the stables' search (3 s), then the one for fires; idling from 10 s
    CHECK(says(b.reply("beastmaster.idle"), "Boar sits by the fire"));
}

TEST_CASE("idle: a fire or a villager farther than 15 m from the beast is not looked at") {
    RollRig b;
    b.roll(0.0);  // the first scene it can have
    b.reply("beastmaster.give boar");
    fire_at(b, 900, 0, 24);       // 20 m from the boar
    villager_at(b, 902, 20, 4);   // 20 m from it
    roaming(b, "Boar", 1234, 0, 4);
    b.seconds(11);
    CHECK(turns_of(b, 1234).empty());
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).state == AiState::Roaming);
}

TEST_CASE("idle: a new scene every 30 to 60 s; the same scene is kept without a second turn") {
    RollRig b;
    b.roll(0.0);  // settle; the next pick 30 s later
    b.reply("beastmaster.give wolf");
    fire_at(b, 900, 4, 4);
    roaming(b, "Wolf", 1234, 0, 4);
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    CHECK(turns_of(b, 1234).empty());
    b.roll(0.6);  // by the fire; the next pick 60 s later
    b.seconds(29);
    CHECK(turns_of(b, 1234).empty());
    b.seconds(1);
    REQUIRE(turns_of(b, 1234).size() == 1u);
    CHECK(turns_of(b, 1234)[0].yaw_deg == doctest::Approx(90.0));
    CHECK(asleep(b, 1234));
    b.seconds(60);  // by the fire again
    CHECK(turns_of(b, 1234).size() == 1u);
    CHECK(asleep(b, 1234));
    b.roll(0.99);  // sniffing about
    b.seconds(60);
    CHECK(awake(b, 1234));
}

TEST_CASE("idle: at night one beast keeps watch facing away from its owner while the sleepers settle; a lone wolf settles") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.99);  // by day this is sniffing about
    set_daytime(b.r.fake, 23.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    roaming(b, "Wolf", 1234, 0, 4);
    roaming(b, "Boar", 1235, 0, -4);
    b.seconds(11);
    CHECK(asleep(b, 1234));  // the wolf settles
    const auto watch = turns_of(b, 1235);
    REQUIRE(watch.size() == 1u);
    CHECK(std::abs(watch[0].yaw_deg) == doctest::Approx(180.0));  // away from its owner at (0, 10, 0)
    CHECK(asleep(b, 1235));                                      // a boar on watch stands still
    CHECK(turns_of(b, 1234).empty());
    set_daytime(b.r.fake, 12.0);
    b.seconds(60);  // the next picks are the day's
    CHECK(awake(b, 1234));
    CHECK(awake(b, 1235));
    b.reply("beastmaster.dismiss Boar");
    set_daytime(b.r.fake, 23.0);
    b.seconds(11);
    CHECK(asleep(b, 1234));  // alone it settles
}

TEST_CASE("idle: a turn the game refuses is skipped; the beast still stays put") {
    RollRig b;
    b.roll(0.0);
    b.reply("beastmaster.give boar");
    fire_at(b, 900, 4, 4);
    roaming(b, "Boar", 1234, 0, 4);
    b.r.fake.teleport_ok = false;  // e.g. a beast spawned a moment ago reads as dead
    b.seconds(11);
    CHECK(turns_of(b, 1234).size() == 1u);
    CHECK(asleep(b, 1234));
    CHECK(b.host->status("beastmaster") == "running");
}

TEST_CASE("idle: a beast that comes within 15 m of its owner while they idle gets a scene too") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    roaming(b, "Wolf 2", 1235, 0, -16);  // 16 m away: not in the idling
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    REQUIRE(awake(b, 1235));
    place(b.r.fake, 1235, 0, 10, -5);  // it comes back to its owner
    a_tenth(b);
    CHECK(asleep(b, 1235));
    CHECK(asleep(b, 1234));
}

TEST_CASE("idle: at the mod's start or a reload every player-side creature left with the Sleep bit is woken; a wild one is left alone") {
    BeastRig b;
    for (uint32_t id : {1300u, 1301u}) {
        creature(b, id, 5, 5, id == 1300u ? kPlayerAlly : kWildBeast);
        auto& ai = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, id);
        ai.enabledFeatures = kSleepBit | 4u;
        ai.state = AiState::Sleep;
        ai.sleepEndTime.value = 1000000000000000000LL;
    }
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");  // the script reloads; a second is played
    CHECK(awake(b, 1300));
    CHECK(ai_now(b, 1300).enabledFeatures == 4u);
    CHECK(ai_now(b, 1300).state == AiState::Idle);
    CHECK(asleep(b, 1301));
}

TEST_CASE("idle: an error in the idle code wakes every beast of the idling and is logged; the mod runs on") {
    RollRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n", "emf.teleport = function() error(\"teleport broke\") end\n");
    b.roll(0.0);  // settle; the next pick 30 s later
    b.reply("beastmaster.give wolf");
    fire_at(b, 900, 4, 4);
    roaming(b, "Wolf", 1234, 0, 4);
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    b.roll(0.6);  // by the fire: the turn fails with an error
    b.seconds(30);
    CHECK(awake(b, 1234));
    auto logged = [&] {
        size_t n = 0;
        for (const auto& l : b.r.fake.log) n += has(l, "idle: ") && has(l, "teleport broke");
        return n;
    };
    CHECK(logged() == 1u);
    CHECK(b.host->status("beastmaster") == "running");
    b.seconds(11);  // idling again, by the fire again: the same error, not logged again
    CHECK(awake(b, 1234));
    CHECK(logged() == 1u);
}

TEST_CASE("idle: beastmaster.idle says what each beast does") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    fire_at(b, 900, 4, -4);  // 4 m east of the boar
    roaming(b, "Wolf", 1234, 0, 4);
    roaming(b, "Boar", 1235, 0, -4);
    b.seconds(5);
    CHECK(has(b.reply("beastmaster.idle"), "Your beasts are not idling"));
    b.seconds(6);
    const std::string idle = b.reply("beastmaster.idle");
    CAPTURE(idle);
    CHECK(has(idle, "Wolf settles (lying down"));
    CHECK(has(idle, "Boar sits by the fire (standing still, turned"));
}

TEST_CASE("idle: at night with only wolves and hounds out none keeps watch: they all settle") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.99);  // by day this is sniffing about
    set_daytime(b.r.fake, 23.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give hound");
    roaming(b, "Wolf", 1234, 0, 4);
    roaming(b, "Hound", 1235, 0, -4);
    b.seconds(11);
    CHECK(asleep(b, 1234));
    CHECK(asleep(b, 1235));
    CHECK(turns_of(b, 1234).empty());
    CHECK(turns_of(b, 1235).empty());
}

TEST_CASE("idle: a turned beast keeps facing: the game's turning (Rotate, RotateWhileStanding, IdleTurn) is off while it is held, and back as it was when it gets up") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.give wolf");
    fire_at(b, 900, 4, 4);
    roaming(b, "Boar", 1234, 0, 4);
    roaming(b, "Wolf", 1235, 0, -4);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).disabledFeatures = kRotate | 1u;  // Rotate off already
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    REQUIRE(turns_of(b, 1234).size() == 1u);
    CHECK(ai_now(b, 1234).disabledFeatures == (kRotateBits | 1u));
    REQUIRE(asleep(b, 1235));  // settled, not turned: its turning is left alone
    CHECK(ai_now(b, 1235).disabledFeatures == 0u);
    place(b.r.fake, 1, 2.5, 10, 0);
    one_step(b);
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).disabledFeatures == (kRotate | 1u));  // only what was on before stays off
}

TEST_CASE("idle: the Sleep state is a lease: the game's time plus 120 s, renewed every 5 s while held; the game's own sleep check is pushed far ahead") {
    RollRig b;
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    const double called = b.r.fake.tick / 60.0;
    roaming(b, "Wolf", 1234, 0, 4);  // spawned at the game's time kSpawnNs
    auto lease = [&] { return kSpawnNs + static_cast<int64_t>((b.r.fake.tick / 60.0 - called) * 1e9) + 120000000000LL; };
    b.seconds(11);
    REQUIRE(asleep(b, 1234));
    CHECK(ai_now(b, 1234).sleepEndTime.value == lease());
    CHECK(ai_now(b, 1234).nextSleepCheckTime.value > kSpawnNs + 900000000000000000LL);
    const int64_t first = ai_now(b, 1234).sleepEndTime.value;
    b.seconds(4);
    CHECK(ai_now(b, 1234).sleepEndTime.value == first);
    b.seconds(1);
    CHECK(ai_now(b, 1234).sleepEndTime.value == lease());  // renewed
    CHECK(ai_now(b, 1234).sleepEndTime.value == first + 5000000000LL);
}

TEST_CASE("idle: without a call's spawn time the game's time is taken from the AI's own state change; until then nothing is held") {
    RollRig b;
    b.roll(0.0);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    REQUIRE(has(b.reply("beastmaster.tame"), "Taming"));
    b.seconds(4);
    REQUIRE(has(b.reply("beastmaster.list"), "1. Wolf - wolf, loyalty 1, out"));  // tamed, never called
    auto& ai = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 50);
    ai.guardEntityId.id = 1;
    ai.state = AiState::Roaming;
    ai.stateChangeTime.value = 1000000000;
    b.seconds(12);
    CHECK(awake(b, 50));  // idling, but the game's time is not known yet
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 50).stateChangeTime.value = 3000000000000LL;  // its state changes now
    a_tenth(b);
    CHECK(asleep(b, 50));
    CHECK(ai_now(b, 50).sleepEndTime.value == 3000000000000LL + 120000000000LL);
}

TEST_CASE("idle: a beast's Sleep bit is off once it gets up, also when the bit was on before") {
    RollRig b;
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    b.seconds(8);  // after the search at half of idle_s
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).enabledFeatures = kSleepBit | 2u;
    b.seconds(3);
    REQUIRE(asleep(b, 1234));
    place(b.r.fake, 1, 2.5, 10, 0);
    one_step(b);
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).enabledFeatures == 2u);
}

TEST_CASE("idle: a beast takes part only while its AI idles, roams or guards; one the game moves on (a fall, water) drops out alone") {
    RollRig b;
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).state = AiState::AvoidWater;
    b.seconds(11);
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).state == AiState::AvoidWater);  // nothing written
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).state = AiState::Roaming;
    a_tenth(b);
    REQUIRE(asleep(b, 1234));
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).state = AiState::Falling;  // the game moves it on
    a_tenth(b);
    CHECK(awake(b, 1234));
    CHECK(ai_now(b, 1234).state == AiState::Falling);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 1234).state = AiState::Guard;
    a_tenth(b);
    CHECK(asleep(b, 1234));
}

TEST_CASE("idle: an error drops the search under way; the next waits 30 s") {
    RollRig b({{"idle_s", "3"}});
    b.edit_main("local wild_mod = require(\"wild\")\n", "emf.teleport = function() error(\"teleport broke\") end\n");
    b.roll(0.0);  // settle; the next pick 30 s later
    b.reply("beastmaster.give wolf");
    fire_at(b, 900, 4, 4);
    for (uint32_t id = 5000; id < 7900; ++id) add_entity(b.r.fake, id);  // a search takes 3 of the rig's long steps
    roaming(b, "Wolf", 1234, 0, 4);
    b.seconds(10);  // searched from 2 s of stillness on; idling from 3 s
    REQUIRE(asleep(b, 1234));
    creature(b, 7950, 30, 30, kPlayerAlly);  // a player-side creature left asleep, the last entity
    auto& stray = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 7950);
    stray.enabledFeatures = kSleepBit;
    stray.state = AiState::Sleep;
    stray.sleepEndTime.value = 1000000000000000000LL;
    b.seconds(23);  // 33 s: the next search has begun (30 s after the first)
    REQUIRE(asleep(b, 7950));
    b.roll(0.6);  // the pick at 34 s: by the fire, whose turn fails with an error
    b.seconds(1);
    REQUIRE(awake(b, 1234));
    b.roll(0.0);
    b.seconds(5);
    CHECK(asleep(b, 7950));  // the search under way was dropped
    b.seconds(35);
    CHECK(awake(b, 7950));  // the next one, 30 s after the error
}

// edit_main's reload check compares modification times, so two edits in a row must never get the same one: the system
// clock moves in steps of about 15 ms, and on a fast machine (CI) an edit made right after another fell in the same step,
// was not seen as a change, and the test ran on the old script.
TEST_CASE("rig: write_later gives every write a newer modification time, however fast they follow each other") {
    BeastRig b;
    const std::wstring path = b.folder + L"\\scratch.lua";
    auto stamp = [&] {
        WIN32_FILE_ATTRIBUTE_DATA d{};
        REQUIRE(GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d));
        return (static_cast<uint64_t>(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
    };
    write_later(path, "0", 1);
    uint64_t last = stamp();
    for (int i = 1; i < 300; ++i) {
        write_later(path, std::to_string(i), 1);
        const uint64_t now = stamp();
        REQUIRE(now > last);
        last = now;
    }
}

// ---- home: the beasts a player left at home live in the Large Stable near them ----
namespace {
constexpr double kPi = 3.14159265358979;
constexpr const char* kHomeBoar = "255fd8d9-4447-445d-8ffc-4d9dc0afdd16";
constexpr const char* kHomeHound = "87575915-bc75-4611-ab71-0cd4e79535b1";
constexpr const char* kHomeSabretooth = "50b96064-3ffc-47a2-8c7d-1d592a3c459c";
constexpr const char* kHomeAurochs = "d5f2b8e3-7c4a-4e9f-8b21-6a3c8d4e0f02";
// A Large Stable (the beasts pack's) `id` at (x, 10, z) in the base of the flame altar 900 at (0, 0), turned `yaw_deg`
// (0: its open side +z, 90: +x).
void large_stable(BeastRig& b, uint32_t id, double x, double z, double yaw_deg = 0) {
    flame_altar(b, 900, 0, 0);
    stable_prop(b, id, x, 10, z, kLargeOwnStableModel);
    auto& q = live_of<ecs::CurrentTransform>(b, id).transform.orientation;
    const double h = yaw_deg * kPi / 360.0;
    q.x = 0;
    q.y = static_cast<float>(std::sin(h));
    q.z = 0;
    q.w = static_cast<float>(std::cos(h));
}
// The creatures the next `n` spawns make: wild, level 1, 100 health, a SpawnTime (the game's clock), an AI state.
void homes_ready(BeastRig& b, int n) {
    const uint32_t first = b.r.fake.next_spawn_id;
    b.spawnable(n);
    for (int i = 0; i < n; ++i) {
        const uint32_t id = first + static_cast<uint32_t>(i);
        component<ecs::SpawnTime>(b.r.fake, id).spawnTime.value = kSpawnNs;
        component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, id);
    }
}
bool spawned_as(const Fake::Spawn& s, const char* guid) {
    const auto g = guid_bytes(guid);
    return std::memcmp(s.guid, g.data(), 16) == 0;
}
// A world point (x, z) in the frame of a stable at (sx, sz) turned yaw_deg: across it (first) and out of its open side.
std::pair<double, double> local_of(double x, double z, double sx, double sz, double yaw_deg) {
    const double a = yaw_deg * kPi / 180.0, dx = x - sx, dz = z - sz;
    return {dx * std::cos(a) - dz * std::sin(a), dx * std::sin(a) + dz * std::cos(a)};
}
// On the Large Stable's plank floor, between its walls (the Stable's inner floor times 1.6).
bool on_floor(const std::pair<double, double>& l) {
    return l.first > -2.34 && l.first < 2.49 && l.second > -1.44 && l.second < 2.27;
}
// The yaw of the last turn (a teleport with a yaw) asked for entity `id`, in [-180, 180); nan when none.
double last_yaw(BeastRig& b, uint32_t id) {
    double yaw = std::nan("");
    for (const auto& t : b.r.fake.teleports)
        if (t.entity == id && (t.flags & EMF_TELEPORT_FACE_YAW)) yaw = t.yaw_deg;
    return std::isnan(yaw) ? yaw : std::fmod(std::fmod(yaw + 180.0, 360.0) + 360.0, 360.0) - 180.0;
}
// Teleports with a ground search (a put-back, not a turn in place) asked for entity `id` to (x, z).
size_t moves_to(BeastRig& b, uint32_t id, double x, double z) {
    size_t n = 0;
    for (const auto& t : b.r.fake.teleports)
        n += t.entity == id && (t.flags & EMF_TELEPORT_FIND_GROUND) && std::abs(t.x - x) < 0.01 && std::abs(t.z - z) < 0.01;
    return n;
}
bool destroyed(BeastRig& b, uint32_t id) {
    return std::count(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), id) > 0;
}
// A save of player 1's beasts (`lines`: "b ..." lines) in a world that has had a stable, loaded.
void home_save(BeastRig& b, const std::string& lines) {
    write(b.data, lines + "s 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
}
// Player 1's three beasts at home (three_beasts: Fang the wolf, Tusk the boar, Rex the hound) and a Large Stable at
// (10, 10, 0), found by the next search: they show up in it as 1234, 1235, 1236.
// The orders on `enemy` so far.
std::vector<EmfEnemyOrder> orders_of(BeastRig& b, uint32_t enemy) {
    std::vector<EmfEnemyOrder> out;
    for (const auto& o : b.r.fake.orders)
        if (o.enemy == enemy) out.push_back(o);
    return out;
}
void home_three(BeastRig& b, double yaw_deg = 0) {
    three_beasts(b);
    large_stable(b, 950, 10, 0, yaw_deg);
    homes_ready(b, 3);
    b.seconds(32);
}
}  // namespace

TEST_CASE("home: the beasts a player left at home show up in the Large Stable near them, each on a spot of its own on "
          "its floor, as their allies keeping to the stable") {
    BeastRig b;
    home_three(b);
    REQUIRE(b.r.fake.spawns.size() == 3);
    CHECK(spawned_as(b.r.fake.spawns[0], kWolfTemplate));
    CHECK(spawned_as(b.r.fake.spawns[1], kHomeBoar));
    CHECK(spawned_as(b.r.fake.spawns[2], kHomeHound));
    const auto guards = b.guards();
    for (uint32_t i = 0; i < 3; ++i) {
        const auto& s = b.r.fake.spawns[i];
        CHECK(on_floor(local_of(s.x, s.z, 10, 0, 0)));
        CHECK(s.y > 10.0);
        CHECK(s.y < 11.0);
        CHECK(b.faction(1234 + i) == kPlayerAlly);
        CHECK(std::count(guards.begin(), guards.end(), std::make_pair(1234 + i, 950u)) >= 1);
        for (uint32_t j = 0; j < i; ++j)
            CHECK(std::hypot(s.x - b.r.fake.spawns[j].x, s.z - b.r.fake.spawns[j].z) >= 1.0);
    }
    b.seconds(5);
    CHECK(b.r.fake.spawns.size() == 3);  // once
    CHECK(b.r.fake.destroyed.empty());
}

TEST_CASE("home: a Large Stable turned 90 degrees has its spots turned with it; the beasts turn to face out of its open "
          "side") {
    BeastRig b;
    home_three(b, 90);
    REQUIRE(b.r.fake.spawns.size() == 3);
    // the first spot, 1.75 m to the left and 0.95 m out, turned with the stable: 0.95 m along +x, 1.75 m along +z
    CHECK(b.r.fake.spawns[0].x == doctest::Approx(10.95));
    CHECK(b.r.fake.spawns[0].z == doctest::Approx(1.75));
    for (const auto& s : b.r.fake.spawns) CHECK(on_floor(local_of(s.x, s.z, 10, 0, 90)));
    b.seconds(2);
    for (uint32_t id : {1234u, 1235u, 1236u}) {
        const double yaw = last_yaw(b, id);
        REQUIRE_FALSE(std::isnan(yaw));
        CHECK(std::abs(yaw - 90) <= 20.5);
    }
}

TEST_CASE("home: a beast at home strolls first, then rests in the game's Sleep state (a wolf lies down, a boar stands "
          "still), then strolls again near the stable") {
    RollRig b;
    b.roll(0.0);  // the shortest scenes: a first stroll of 5 s, a rest of 40 s, a stroll of 15 s
    home_three(b);
    CHECK(awake(b, 1234));
    b.seconds(6);
    CHECK(asleep(b, 1234));
    CHECK(asleep(b, 1235));
    const size_t guarded = b.guards().size();
    b.seconds(40);
    CHECK(awake(b, 1234));
    CHECK(b.guards().size() > guarded);  // told to keep to the stable again
    b.seconds(15);
    CHECK(asleep(b, 1234));
}

TEST_CASE("home: a beast off the floor when its stroll ends is put back on its spot before it rests; one 6 m or more "
          "from the middle for 3 s at once") {
    RollRig b;
    b.roll(0.0);
    home_three(b);
    REQUIRE(b.r.fake.spawns.size() == 3);
    const Fake::Spawn spot = b.r.fake.spawns[0];
    place(b.r.fake, 1234, 10, 10, 4);  // it strolled out of the open side, 4 m from the middle
    b.seconds(6);
    REQUIRE(asleep(b, 1234));
    CHECK(moves_to(b, 1234, spot.x, spot.z) == 1);
    place(b.r.fake, 1234, spot.x, spot.y, spot.z);
    place(b.r.fake, 1235, 10, 10, 9);  // 9 m out
    const size_t before = moves_to(b, 1235, b.r.fake.spawns[1].x, b.r.fake.spawns[1].z);
    b.seconds(2);
    CHECK(moves_to(b, 1235, b.r.fake.spawns[1].x, b.r.fake.spawns[1].z) == before);
    b.seconds(3);
    CHECK(moves_to(b, 1235, b.r.fake.spawns[1].x, b.r.fake.spawns[1].z) == before + 1);
}

// As for a beast out: another mod's move order (EMF 0.6.8) walks a beast at home somewhere; Beastmaster put it back on
// its spot, told it to guard the stable and held it asleep meanwhile, so the move never got anywhere.
TEST_CASE("home: a beast at home on another mod's move order is left alone (not put back, turned, told to guard the "
          "stable or held asleep); after the move it is put back") {
    RollRig b;
    b.roll(0.0);
    home_three(b);
    REQUIRE(b.r.fake.spawns.size() == 3);
    const Fake::Spawn spot = b.r.fake.spawns[0];
    b.seconds(6);
    REQUIRE(asleep(b, 1234));
    auto stable_guards = [&b] {
        const auto sent = b.guards();
        return std::count(sent.begin(), sent.end(), std::make_pair(1234u, 950u));
    };
    const auto guards_before = stable_guards();
    const size_t teleports_before = teleports_of(b.r.fake, 1234);
    b.r.fake.moving[1234] = 7;
    b.seconds(1);
    CHECK(awake(b, 1234));  // got up: the move can go
    place(b.r.fake, 1234, 10, 10, 9);  // 9 m out of the open side, walking
    b.seconds(40);                     // past its rest and the next stroll's end
    CHECK(teleports_of(b.r.fake, 1234) == teleports_before);
    CHECK(stable_guards() == guards_before);
    CHECK(awake(b, 1234));
    CHECK_FALSE(destroyed(b, 1234));
    CHECK(b.r.fake.spawns.size() == 3);
    b.r.fake.moving.erase(1234);  // the move ended (EMF gives it back to the stable); still 9 m out
    b.seconds(5);
    CHECK(moves_to(b, 1234, spot.x, spot.z) >= 1);
}

TEST_CASE("home: a beast at home never fights (its aggro and chosen targets are cleared within a tenth of a second) and is healed to "
          "full every second") {
    BeastRig b;
    home_three(b);
    creature(b, 70, 20, 10, kSkeletonFoe);
    fighting(b, 1234, 70);
    a_tenth(b);
    CHECK_FALSE(still_fighting(b, 1234));
    b.r.fake.attrs[{1235, EMF_ATTR_HEALTH}] = 40;
    b.seconds(1);
    CHECK(b.added(1235, EMF_ATTR_HEALTH, 60));
}

// pace.lua: what is done ten times a second is done at every step while there is something to do.
TEST_CASE("pace: a passive beast and one at home lose a fight within a tenth of a second, and after that at the next step for a while") {
    for (const bool at_home : {false, true}) {
        CAPTURE(at_home);
        BeastRig b;
        if (at_home) {
            home_three(b);
        } else {
            wolf_out(b);
            b.reply("beastmaster.mode passive");
        }
        creature(b, 70, 0, 12, kSkeletonFoe);
        b.seconds(2);
        for (int phase = 0; phase < 7; ++phase) {
            CAPTURE(phase);
            b.steps(180 + phase);  // nothing to do for a while
            fighting(b, 1234, 70);
            b.steps(6);
            CHECK_FALSE(still_fighting(b, 1234));
            for (int i = 0; i < 20; ++i) {  // the game picks again and again
                fighting(b, 1234, 70);
                b.steps(1);
                CHECK_FALSE(still_fighting(b, 1234));
            }
        }
    }
}

TEST_CASE("home: a beast called leaves the stable at once and comes beside its owner; sent home, it shows up in the "
          "stable again") {
    BeastRig b;
    home_three(b);
    next_beast(b, 1237);
    CHECK(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);
    CHECK(destroyed(b, 1234));
    REQUIRE(b.r.fake.spawns.size() == 4);
    CHECK(b.r.fake.spawns[3].x == doctest::Approx(2));  // beside its owner
    b.seconds(3);
    CHECK(b.r.fake.spawns.size() == 4);
    homes_ready(b, 1);
    b.reply("beastmaster.dismiss Fang");
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 5);
    CHECK(spawned_as(b.r.fake.spawns[4], kWolfTemplate));
    CHECK(on_floor(local_of(b.r.fake.spawns[4].x, b.r.fake.spawns[4].z, 10, 0, 0)));
}

TEST_CASE("home: the beasts leave when their owner is more than 70 m from the stable, and show up again within 50 m") {
    BeastRig b;
    home_three(b);
    place(b.r.fake, 1, 70, 10, 0);  // 60 m: they stay
    b.seconds(2);
    CHECK(b.r.fake.destroyed.empty());
    place(b.r.fake, 1, 90, 10, 0);  // 80 m
    b.seconds(2);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
    homes_ready(b, 3);
    place(b.r.fake, 1, 65, 10, 0);  // 55 m: not yet
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 3);
    place(b.r.fake, 1, 40, 10, 0);  // 30 m
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 6);
}

TEST_CASE("home: a Large Stable has room for 4 beasts: with 6 at home, the first 4 in list order show") {
    BeastRig b;
    home_save(b, "b 0x00000000000000aa wolf 0 0 A\nb 0x00000000000000aa boar 0 0 B\nb 0x00000000000000aa hound 0 0 C\n"
                 "b 0x00000000000000aa sabretooth 0 0 D\nb 0x00000000000000aa wolf 0 0 E\nb 0x00000000000000aa boar 0 0 F\n");
    large_stable(b, 950, 10, 0);
    homes_ready(b, 6);
    b.seconds(32);
    REQUIRE(b.r.fake.spawns.size() == 4);
    CHECK(spawned_as(b.r.fake.spawns[3], kHomeSabretooth));
}

TEST_CASE("home: the Stable and the animal beds show no beasts; a Large Stable more than 50 m from the player shows none") {
    BeastRig b;
    three_beasts(b);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 951, 10, 10, 0, kOwnStableModel);
    stable_prop(b, 952, -10, 10, 0, kLargeStableModel);  // the large animal bed
    large_stable(b, 950, 60, 0);
    homes_ready(b, 3);
    b.seconds(32);
    CHECK(b.reply("beastmaster.stable list").find("3. ") != std::string::npos);  // all three are stables
    CHECK(b.r.fake.spawns.empty());
    place(b.r.fake, 1, 15, 10, 0);  // 45 m from the Large Stable
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 3);
}

TEST_CASE("home: a beast at home that dies anyway is removed and shows up again 60 s later; its owner loses nothing") {
    BeastRig b;
    home_three(b);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.seconds(2);
    CHECK(destroyed(b, 1234));  // its body
    homes_ready(b, 1);
    b.seconds(50);
    CHECK(b.r.fake.spawns.size() == 3);
    b.seconds(10);
    REQUIRE(b.r.fake.spawns.size() == 4);
    CHECK(spawned_as(b.r.fake.spawns[3], kWolfTemplate));
    next_beast(b, 1238);
    CHECK(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);  // no rest
}

TEST_CASE("home: a player building within 20 m of the Large Stable sends its beasts away; they come back 5 s after the "
          "building stops") {
    BeastRig b;
    home_three(b);
    building(b.r.fake, 1, true);
    b.seconds(2);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
    homes_ready(b, 3);
    b.seconds(5);
    CHECK(b.r.fake.spawns.size() == 3);
    building(b.r.fake, 1, false);
    b.seconds(3);
    CHECK(b.r.fake.spawns.size() == 3);
    b.seconds(4);
    CHECK(b.r.fake.spawns.size() == 6);
}

TEST_CASE("home: with the setting home_beasts off no beast shows; turned off while they show, they leave") {
    BeastRig off({{"home_beasts", "false"}});
    home_three(off);
    CHECK(off.r.fake.spawns.empty());
    BeastRig b;
    home_three(b);
    REQUIRE(b.r.fake.spawns.size() == 3);
    b.r.fake.settings["beastmaster.home_beasts"] = "false";
    b.seconds(2);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
    b.seconds(5);
    CHECK(b.r.fake.spawns.size() == 3);
}

TEST_CASE("home: a beast whose pack is not installed does not show (the others do) and is tried again after 5 minutes") {
    BeastRig b;
    home_save(b, "b 0x00000000000000aa aurochs 0 0 Horns\nb 0x00000000000000aa wolf 0 0 Fang\n");
    b.r.fake.missing_templates.insert(guid_bytes(kHomeAurochs));
    large_stable(b, 950, 10, 0);
    homes_ready(b, 1);
    b.seconds(32);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(spawned_as(b.r.fake.spawns[0], kWolfTemplate));
    b.r.fake.missing_templates.clear();
    homes_ready(b, 1);
    b.seconds(60);
    CHECK(b.r.fake.spawns.size() == 1);
    b.seconds(250);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(spawned_as(b.r.fake.spawns[1], kHomeAurochs));
}

TEST_CASE("home: idle's search for player-side creatures left asleep leaves the beasts resting at home asleep") {
    RollRig b;
    b.roll(0.0);
    home_three(b);
    b.seconds(6);
    REQUIRE(asleep(b, 1236));
    out_at(b, "Fang", 1237, 0, 4);  // a beast out: its owner stands still, idle searches the world
    b.seconds(8);
    CHECK(asleep(b, 1236));
    CHECK(asleep(b, 1235));
}

TEST_CASE("home: after a reload of the script the beasts it had at home are taken out of the world before new ones "
          "show up; a player's beast out that stands in the stable stays") {
    BeastRig b;
    home_three(b);
    creature(b, 1300, 10.5, 0.5, kPlayerAlly);  // someone's beast out, on the floor: it guards its owner
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1300).guardEntityId.id = 1;
    creature(b, 1301, 9.5, 0.5, kPlayerAlly);  // a player-side creature that is no beast (another graph): a villager
    for (uint32_t id : {1234u, 1235u, 1236u, 1300u}) {  // beasts: they run a beast's animation graph
        auto g = guid_bytes(id == 1236 ? "b3a7c2e1-5f4d-4c8b-9e21-7a0d4b6e2f05" : kWolfGraph);  // or a pack's copy of one
        g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
        b.r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, id}] = g;
    }
    homes_ready(b, 3);
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(33);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
    CHECK_FALSE(destroyed(b, 1300));
    CHECK_FALSE(destroyed(b, 1301));
    CHECK(b.r.fake.spawns.size() == 6);
}

TEST_CASE("beastmaster: after a reload of the script the body a beast had is taken out before the beast comes back; "
          "another player's creature and a villager stay") {
    BeastRig b({{"home_beasts", "0"}});
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    component<ecs::SpawnTime>(b.r.fake, 1234).spawnTime.value = kSpawnNs;
    b.seconds(3);
    creature(b, 1300, 3, 0, kPlayerAlly);  // no beast's graph: a villager
    b.beast(1301, kWolfGraph, 28, 0, kPlayerAlly, 100, 100);  // a wolf of another mod that guards player 2
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1301).guardEntityId.id = 2;
    auto g = guid_bytes(kWolfGraph);
    g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
    b.r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, 1234}] = g;
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 1;
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(10);
    CHECK(destroyed(b, 1234));
    CHECK_FALSE(destroyed(b, 1300));
    CHECK_FALSE(destroyed(b, 1301));
    CHECK(b.r.fake.spawns.size() == 2);
}

TEST_CASE("beastmaster: after a load a creature on a beast's old entity id that spawned at another time is left alone") {
    BeastRig b({{"home_beasts", "0"}});
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    component<ecs::SpawnTime>(b.r.fake, 1234).spawnTime.value = kSpawnNs;
    b.seconds(3);
    CHECK(b.saved().find("v 0x00000000000000aa 1234 ") != std::string::npos);
    live_of<ecs::SpawnTime>(b, 1234).spawnTime.value = kSpawnNs + 5000000000LL;
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(10);
    CHECK_FALSE(destroyed(b, 1234));
    CHECK(b.r.fake.spawns.size() == 2);
}

TEST_CASE("home: an entity id the game gave to another creature is not ours any more: it is left alone, and the beast "
          "shows up again on a new one") {
    BeastRig b;
    home_three(b);
    b.seconds(2);                                                                 // its SpawnTime is known
    live_of<ecs::SpawnTime>(b, 1234).spawnTime.value = kSpawnNs + 5000000000LL;  // another creature on the id now
    homes_ready(b, 1);
    b.seconds(2);
    CHECK_FALSE(destroyed(b, 1234));
    REQUIRE(b.r.fake.spawns.size() == 4);
    CHECK(spawned_as(b.r.fake.spawns[3], kWolfTemplate));
}

TEST_CASE("home: a creature that does not become a player-side one is taken out at once, and its beast is not tried "
          "again for 5 minutes") {
    BeastRig b;
    home_save(b, "b 0x00000000000000aa wolf 0 0 Fang\n");
    large_stable(b, 950, 10, 0);
    homes_ready(b, 3);
    b.r.fake.components.erase({ecs::Faction::kHash, 1234});  // nothing to write its faction into
    b.seconds(32);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(destroyed(b, 1234));
    b.seconds(10);
    CHECK(b.r.fake.spawns.size() == 1);
}

TEST_CASE("home: the game's time is taken again from each new beast at home, so its Sleep lease follows the game's "
          "clock") {
    RollRig b;
    b.roll(0.0);
    home_three(b);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.seconds(2);
    homes_ready(b, 1);  // 1237: the game's clock runs 1000 s ahead of the first beast's by now
    live_of<ecs::SpawnTime>(b, 1237).spawnTime.value = kSpawnNs + 1000000000000LL;
    b.seconds(60);
    REQUIRE(b.r.fake.spawns.size() == 4);
    b.seconds(8);
    REQUIRE(asleep(b, 1237));
    const int64_t ahead = ai_now(b, 1237).sleepEndTime.value - (kSpawnNs + 1000000000000LL);
    CHECK(ahead >= 120000000000LL);  // the lease: the game's time plus 120 s
    CHECK(ahead <= 140000000000LL);
}

TEST_CASE("home: a beast the game's Sleep state cannot hold strolls on, without being turned again every second") {
    RollRig b;
    b.roll(0.0);
    home_three(b);
    b.r.fake.components.erase({ecs::DynamicEnemy01BehaviorState::kHash, 1235});
    const size_t before = turns_of(b, 1235).size();
    b.seconds(12);
    CHECK(turns_of(b, 1235).size() <= before + 2);
}

TEST_CASE("home: with make_room off the beasts at home stay while someone builds near the stable") {
    BeastRig b({{"make_room", "false"}});
    home_three(b);
    building(b.r.fake, 1, true);
    b.seconds(3);
    CHECK(b.r.fake.destroyed.empty());
}

TEST_CASE("home: beastmaster.home says where your beasts at home are and what they do") {
    BeastRig b;
    three_beasts(b);
    CHECK(b.reply("beastmaster.home").find("None of your beasts is in a Large Stable now") != std::string::npos);
    large_stable(b, 950, 10, 0);
    homes_ready(b, 3);
    b.seconds(32);
    const std::string text = b.reply("beastmaster.home");
    CHECK(text.find("Fang: in the Large Stable at 10, 10, 0, strolling") != std::string::npos);
    CHECK(text.find("Rex: in the Large Stable at 10, 10, 0") != std::string::npos);
}

TEST_CASE("home: a beast at home has the health it has when called (its role, loyalty and talents)") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    three_beasts(b);
    large_stable(b, 950, 10, 0);
    homes_ready(b, 3);
    for (uint32_t id : {1234u, 1235u, 1236u}) component<ecs::Health>(b.r.fake, id).dataStorage[2] = 100;
    b.seconds(33);
    REQUIRE(b.r.fake.spawns.size() == 3);
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 20);  // the wolf's role: 1.2x
    CHECK(now_of<ecs::Health>(b, 1235).dataStorage[3] == 70);  // the boar's: 1.7x
}

TEST_CASE("home: a change of Beast health reaches the beasts at home at once (not only when next shown)") {
    BeastRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    three_beasts(b);
    large_stable(b, 950, 10, 0);
    homes_ready(b, 3);
    for (uint32_t id : {1234u, 1235u, 1236u}) component<ecs::Health>(b.r.fake, id).dataStorage[2] = 100;
    b.seconds(33);
    REQUIRE(b.r.fake.spawns.size() == 3);
    REQUIRE(now_of<ecs::Health>(b, 1234).dataStorage[3] == 20);
    b.r.fake.settings["beastmaster.beast_health"] = "200";
    for (auto& [mod, cb] : b.r.fake.setting_watchers)  // the Mods tab changed it
        if (mod == "beastmaster") cb.first(kServer, "beastmaster", "beast_health", cb.second);
    b.seconds(2);
    CHECK(b.r.fake.spawns.size() == 3);  // the same creatures: none shown again
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 140);  // 100 x 1.2 x 2 - 100
    CHECK(now_of<ecs::Health>(b, 1235).dataStorage[3] == 240);  // 100 x 1.7 x 2 - 100
}

TEST_CASE("home: a monster's hit on a beast at home sends that stable's beasts inside (out of the world); they come "
          "back 30 s after the last hit (home_guards off)") {
    BeastRig b({{"home_guards", "0"}});
    home_three(b);
    creature(b, 70, 14, 4, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1235));
    b.seconds(1);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
    homes_ready(b, 3);
    b.seconds(20);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1));  // the monster hits the player at the stable: still inside
    b.seconds(25);
    CHECK(b.r.fake.spawns.size() == 3);
    b.seconds(7);
    CHECK(b.r.fake.spawns.size() == 6);
}

TEST_CASE("home: a monster's hit on a player at a Large Stable sends its beasts inside; a hit on a player far from it, "
          "or a fall, does not (home_guards off)") {
    BeastRig b({{"home_guards", "0"}});
    home_three(b);
    creature(b, 70, 40, 40, kSkeletonFoe);
    place(b.r.fake, 2, 60, 10, 60);  // player 2, 78 m from the stable
    deliver(b.r.fake, "HitEvent", hit_event(70, 2));
    deliver(b.r.fake, "HitEvent", hit_event(0, 1));  // a fall: no source
    b.seconds(2);
    CHECK(b.r.fake.destroyed.empty());
    deliver(b.r.fake, "HitEvent", hit_event(70, 1));  // player 1, 10 m from the stable
    b.seconds(1);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
}

TEST_CASE("home guards: a monster that hits a player at the Large Stable, or a beast there, has the beasts at home on it; "
          "then the next one near; after the last they stroll again") {
    BeastRig b;
    home_three(b);
    creature(b, 70, 14, 6, kSkeletonFoe);
    creature(b, 71, 20, 8, kSkeletonFoe);
    creature(b, 72, 60, 8, kSkeletonFoe);  // 50 m from the stable
    SUBCASE("a player") { deliver(b.r.fake, "HitEvent", hit_event(70, 1)); }
    SUBCASE("a beast") { deliver(b.r.fake, "HitEvent", hit_event(70, 1235)); }
    b.seconds(1);
    CHECK(b.r.fake.destroyed.empty());  // none goes inside
    for (uint32_t id : {1234u, 1235u, 1236u}) {
        REQUIRE(orders_of(b, id).size() == 1);
        CHECK(orders_of(b, id)[0].target == 70u);
    }
    CHECK(b.noted("Your beasts at home defend the stable."));
    CHECK(b.reply("beastmaster.home").find("defending it") != std::string::npos);
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;
    b.seconds(1);
    CHECK(orders_of(b, 1234).back().target == 71u);
    b.r.fake.attrs[{71, EMF_ATTR_HEALTH}] = 0;
    b.seconds(1);
    const size_t n = orders_of(b, 1234).size();
    CHECK(b.reply("beastmaster.home").find("defending it") == std::string::npos);
    b.seconds(10);
    CHECK(orders_of(b, 1234).size() == n);
}

TEST_CASE("home guards: they stop 20 s after the last hit; their own hits keep the fight going; they are not healed in it") {
    BeastRig b;
    home_three(b);
    creature(b, 70, 14, 6, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1));
    b.seconds(2);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 10;
    b.seconds(2);
    CHECK(b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] == 10);
    b.seconds(13);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 70));
    b.seconds(15);
    CHECK(b.reply("beastmaster.home").find("defending it") != std::string::npos);
    b.seconds(7);
    CHECK(b.reply("beastmaster.home").find("defending it") == std::string::npos);
    b.seconds(2);
    CHECK(b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] > 10);
}

TEST_CASE("home guards: a boss's or a player's hit sends them inside; a hit far from the stable does nothing") {
    BeastRig b;
    home_three(b);
    creature(b, 70, 14, 6, kSkeletonFoe);
    place(b.r.fake, 2, 60, 10, 60);
    deliver(b.r.fake, "HitEvent", hit_event(70, 2));
    b.seconds(2);
    CHECK(orders_of(b, 1234).empty());
    SUBCASE("a boss") {
        component<ecs::Boss>(b.r.fake, 70);
        deliver(b.r.fake, "HitEvent", hit_event(70, 1));
    }
    SUBCASE("a player") { deliver(b.r.fake, "HitEvent", hit_event(2, 1235)); }
    b.seconds(1);
    CHECK(orders_of(b, 1234).empty());
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
}

namespace {
// The game's last answer to teleport `t` (its callback): moved, or failed (given up after it was taken).
void answer(const EmfTeleport& t, bool moved) {
    EmfTeleportResult r{};
    r.size = sizeof r;
    r.entity = t.entity;
    r.status = moved ? EMF_TELEPORT_MOVED : EMF_TELEPORT_FAILED;
    r.flags = EMF_TELEPORT_LAST;
    r.reason = moved ? "" : "given up";
    if (t.cb) t.cb(kServer, &r, t.user);
}
}  // namespace

TEST_CASE("idle: a turn the game took but did not carry out (its teleport failed) is asked again, once") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.6);  // by the fire
    b.reply("beastmaster.give boar");
    fire_at(b, 900, 4, 4);
    roaming(b, "Boar", 1234, 0, 4);
    b.seconds(11);
    auto turns = turns_of(b, 1234);
    REQUIRE(turns.size() == 1u);
    answer(turns[0], false);
    one_step(b);
    turns = turns_of(b, 1234);
    REQUIRE(turns.size() == 2u);
    CHECK(turns[1].yaw_deg == doctest::Approx(90.0));
    answer(turns[1], false);  // failed again: not a third time
    b.seconds(2);
    CHECK(turns_of(b, 1234).size() == 2u);
}

TEST_CASE("home: a beast's turn to face out that the game did not carry out is asked again, at most 3 times") {
    RollRig b;
    b.roll(0.6);  // the longest first stroll (12 s): no turn of a rest meanwhile
    home_three(b);
    size_t answered = 0;
    for (int i = 0; i < 6; ++i) {
        const auto turns = turns_of(b, 1234);
        if (turns.size() > answered) answer(turns.back(), false);  // each turn answered once (the answer is its last)
        answered = turns.size();
        b.seconds(1);
    }
    CHECK(turns_of(b, 1234).size() == 3u);
}

// ---- home: petting the beasts at home, and their night in the Large Stable ----
namespace {
// The last E Pet prompt EMF was asked to put on entity `id` (nullptr when none).
const Fake::Off* pet_prompt(BeastRig& b, uint32_t id) {
    const Fake::Off* last = nullptr;
    for (const auto& o : b.r.fake.offers)
        if (o.entity == id && o.o.verb == EMF_VERB_PET) last = &o;
    return last;
}
// `player` presses E at beast `id`'s Pet prompt.
void pet(BeastRig& b, uint32_t player, uint32_t id) {
    const Fake::Off* o = pet_prompt(b, id);
    REQUIRE(o != nullptr);
    o->cb(kServer, player, id, o->user);
}
size_t pet_prompts(BeastRig& b) {
    size_t n = 0;
    for (const auto& o : b.r.fake.offers) n += o.o.verb == EMF_VERB_PET;
    return n;
}
}  // namespace

TEST_CASE("home: each beast at home carries the game's E Pet prompt; one EMF no longer holds is offered again") {
    BeastRig b;
    with_offers(b.r.api);
    home_three(b);
    b.seconds(2);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(pet_prompt(b, id) != nullptr);
    const size_t before = pet_prompts(b);
    b.seconds(5);
    CHECK(pet_prompts(b) == before);  // held: not asked again
    b.r.fake.offer_active = false;    // EMF dropped them (the beasts streamed out and back)
    b.seconds(11);
    CHECK(pet_prompts(b) >= before + 3);
}

TEST_CASE("home: its owner pets a beast at home: it turns to them, settles for 20 s and earns a loyalty point, once a "
          "game day") {
    BeastRig b;
    with_offers(b.r.api);
    home_three(b);
    b.seconds(2);
    pet(b, 1, 1234);
    CHECK(asleep(b, 1234));
    const auto& s = b.r.fake.spawns[0];
    const double toward = std::atan2(0.0 - s.x, 0.0 - s.z) * 180.0 / kPi;  // player 1 stands at (0, 10, 0)
    REQUIRE_FALSE(std::isnan(last_yaw(b, 1234)));
    CHECK(std::abs(last_yaw(b, 1234) - toward) < 1.0);
    CHECK(noted(b, "Fang enjoys it"));
    CHECK(b.saved().find("y 0x00000000000000aa 1 Fang") != std::string::npos);
    pet(b, 1, 1234);  // again today: a note, no point
    CHECK(noted(b, "again tomorrow"));
    CHECK(b.saved().find("y 0x00000000000000aa 1 Fang") != std::string::npos);
    b.seconds(21);
    CHECK(awake(b, 1234));  // the 20 s are over: it strolls again
}

TEST_CASE("home: a new game day (the dawn) lets a beast earn a point from a pet again") {
    BeastRig b;
    with_offers(b.r.api);
    set_daytime(b.r.fake, 20.0);
    home_three(b);
    b.seconds(2);
    pet(b, 1, 1235);
    CHECK(b.saved().find("y 0x00000000000000aa 1 Tusk") != std::string::npos);
    set_daytime(b.r.fake, 2.0);  // past midnight: the same game day until the dawn
    b.seconds(2);
    pet(b, 1, 1235);
    CHECK(b.saved().find("y 0x00000000000000aa 1 Tusk") != std::string::npos);
    set_daytime(b.r.fake, 7.0);  // the dawn
    b.seconds(2);
    pet(b, 1, 1235);
    CHECK(b.saved().find("y 0x00000000000000aa 2 Tusk") != std::string::npos);
}

TEST_CASE("gift: a beast offered to the player beside is theirs, as it is, once they accept") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 1 Fang\ny 0x00000000000000aa 100 Fang\nfm 0x00000000000000aa passive Fang\nb 0x00000000000000bb boar 0 0 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    CHECK(b.reply("beastmaster.gift Fang").find("within 8 m") != std::string::npos);  // player 2 stands 30 m away
    CHECK(b.reply("beastmaster.accept", 2, 0xBB) == "Nobody offers you a beast now.");
    place(b.r.fake, 2, 3, 10, 0);
    CHECK(b.reply("beastmaster.gift Fang").rfind("You offer Fang", 0) == 0);
    CHECK(b.reply("beastmaster.list").find("Fang") != std::string::npos);  // still theirs
    CHECK(b.reply("beastmaster.accept", 2, 0xBB).rfind("Fang 2 is yours now", 0) == 0);  // the name was taken there
    CHECK(b.reply("beastmaster.list").find("Fang") == std::string::npos);
    CHECK(b.reply("beastmaster.accept", 2, 0xBB) == "Nobody offers you a beast now.");
    b.seconds(2);
    CHECK(b.saved().find("y 0x00000000000000bb 100 Fang 2") != std::string::npos);
    CHECK(b.saved().find("b 0x00000000000000aa") == std::string::npos);
    CHECK_FALSE(says(b.saved(), "fm "));  // it fights as its new owner's others
}

TEST_CASE("gift: an offer ends after a minute, when the beast is gone, or when the two part") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 40 0 Tusk\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    place(b.r.fake, 2, 3, 10, 0);
    CHECK(b.reply("beastmaster.gift Tusk").find("rests") != std::string::npos);
    b.reply("beastmaster.gift Fang");
    b.seconds(61);
    CHECK(b.reply("beastmaster.accept", 2, 0xBB) == "Nobody offers you a beast now.");
    b.reply("beastmaster.gift Fang");
    place(b.r.fake, 2, 30, 10, 0);
    CHECK(b.reply("beastmaster.accept", 2, 0xBB).find("within 8 m") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("Fang") != std::string::npos);
}

TEST_CASE("origin: a gift keeps who made it: its new owner's save names the tamer, and back again it is their own") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\np 0x00000000000000aa t 0x00000000000000aa Fang\n"
                  "b 0x00000000000000bb boar 0 0 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    place(b.r.fake, 2, 3, 10, 0);
    b.reply("beastmaster.gift Fang");
    REQUIRE(b.reply("beastmaster.accept", 2, 0xBB).rfind("Fang 2 is yours now", 0) == 0);
    b.seconds(2);
    CHECK(b.saved().find("p 0x00000000000000bb t 0x00000000000000aa Fang 2") != std::string::npos);
    b.reply("beastmaster.gift Fang 2", 2, 0xBB);
    REQUIRE(b.reply("beastmaster.accept").rfind("Fang 2 is yours now", 0) == 0);
    b.seconds(2);
    CHECK(b.saved().find("p 0x00000000000000aa t 0x00000000000000aa Fang 2") != std::string::npos);
}

namespace {
void find_items(BeastRig& b) {
    b.r.fake.item_names[0x501] = "Food_T1_raw_bad_meat_LeanMeat";
    b.r.fake.item_names[0x502] = "Food_T1_raw_fruit_Red_Berries";
}
void next_dawn(BeastRig& b) {
    set_daytime(b.r.fake, 20.0);
    b.seconds(2);
    set_daytime(b.r.fake, 7.0);
    b.seconds(2);
}
uint32_t put_of(BeastRig& b, uint32_t item) {
    uint32_t n = 0;
    for (const auto& p : b.r.fake.puts)
        if (p.entity == 1 && p.item == item) n += p.count;
    return n;
}
}  // namespace

TEST_CASE("finds: at a dawn the beasts at home find something; one pet hands over what all of them found") {
    BeastRig b;
    with_offers(b.r.api);
    find_items(b);
    set_daytime(b.r.fake, 12.0);
    home_three(b);  // Fang, Tusk and Rex
    b.seconds(2);
    pet(b, 1, 1234);
    CHECK(b.r.fake.puts.empty());  // nothing yet
    b.seconds(6);  // the answer to the pet was read
    next_dawn(b);
    CHECK(noted(b, "3 of your beasts at home found something"));
    b.seconds(2);
    CHECK(b.saved().find("o 0x00000000000000aa 1 Fang") != std::string::npos);
    pet(b, 2, 1234);  // another player's pet takes nothing
    CHECK(b.r.fake.puts.empty());
    pet(b, 1, 1234);
    CHECK(put_of(b, 0x501) + put_of(b, 0x502) >= 4u);
    CHECK(noted(b, "Lean Meat"));
    CHECK_FALSE(noted(b, "meat Lean"));
    b.seconds(2);
    CHECK(b.saved().find("\no ") == std::string::npos);
    const size_t puts = b.r.fake.puts.size();
    pet(b, 1, 1234);
    CHECK(b.r.fake.puts.size() == puts);  // once
}

TEST_CASE("finds: a clock set back a few hours by day is no new dawn; a sleep from the late afternoon into the morning is") {
    BeastRig b;
    with_offers(b.r.api);
    find_items(b);
    set_daytime(b.r.fake, 12.0);
    home_three(b);
    b.seconds(2);
    set_daytime(b.r.fake, 9.0);
    b.seconds(2);
    CHECK_FALSE(noted(b, "found something"));
    set_daytime(b.r.fake, 17.0);
    b.seconds(2);
    set_daytime(b.r.fake, 7.0);
    b.seconds(2);
    CHECK(noted(b, "3 of your beasts at home found something"));
}

TEST_CASE("finds: a beast keeps three finds at most, over a reload too; the setting off, nobody finds or hands over") {
    BeastRig b;
    with_offers(b.r.api);
    find_items(b);
    home_three(b);
    b.seconds(2);
    for (int i = 0; i < 5; ++i) next_dawn(b);
    CHECK(b.saved().find("o 0x00000000000000aa 3 Fang") != std::string::npos);

    BeastRig off({{"home_finds", "0"}});
    with_offers(off.r.api);
    find_items(off);
    home_three(off);
    off.seconds(2);
    next_dawn(off);
    pet(off, 1, 1234);
    CHECK(off.r.fake.puts.empty());
    CHECK(off.saved().find("\no ") == std::string::npos);
}

TEST_CASE("finds: with nobody to pet at the stable, /beastmaster finds there hands them over; far from it, it says where") {
    BeastRig b({{"home_beasts", "0"}});
    find_items(b);
    three_beasts(b);
    large_stable(b, 950, 10, 0, 0);
    b.seconds(32);
    next_dawn(b);
    CHECK(noted(b, "/beastmaster finds"));
    place(b.r.fake, 1, 200, 10, 0);
    CHECK(b.reply("beastmaster.finds").find("Large Stable") != std::string::npos);
    CHECK(b.r.fake.puts.empty());
    place(b.r.fake, 1, 0, 10, 0);
    CHECK(b.reply("beastmaster.finds").find("found") != std::string::npos);
    CHECK_FALSE(b.r.fake.puts.empty());
    const size_t puts = b.r.fake.puts.size();
    CHECK(b.reply("beastmaster.finds").find("nothing") != std::string::npos);
    CHECK(b.r.fake.puts.size() == puts);
}

namespace {
std::string box(BeastRig& b) {  // the messages' rows, as the box shows them
    std::string t;
    for (int i = 1; i <= 9; ++i) {
        const std::string row = b.hud("note" + std::to_string(i));
        if (!row.empty()) t += (t.empty() ? "" : "\n") + row;
    }
    return t;
}
}  // namespace

TEST_CASE("notes: a message shows in the box over the beasts' line, wrapped, for as long as it takes to read") {
    BeastRig b({{"notes_at", "box"}, {"tips", "1"}});
    b.beast(500, kWolfGraph, 10, 0, kWildBeast, 100, 100);
    b.seconds(4);
    CHECK(box(b) == "The wolf near you can be yours. Beat it below 25 % health and\n"
                           "choose Tame on the beast wheel (F3), or choose Feed 3 times\nwith Lean Meat in your bag.");
    CHECK_FALSE(b.noted("can be yours"));
    b.seconds(6);
    CHECK(box(b) != "");
    b.seconds(8);
    CHECK(box(b) == "");
}

TEST_CASE("notes: three messages at most, the newest last; a new world starts with none") {
    BeastRig b({{"notes_at", "box"}});
    b.edit_main("local function now(world)\n\treturn saving.now or world:tick() / 60\nend\n",
                "emf.command(\"test_note\", \"<text>\", function(w, a) tell(w, emf.local_player(), table.concat(a, \" \")) end)\n");
    for (const char* t : {"one", "two", "three", "four"}) b.reply(std::string("beastmaster.test_note ") + t);
    CHECK(box(b) == "two\nthree\nfour");
    const auto colour = [&](const char* line) { return b.r.fake.hud_style[std::string("beastmaster.") + line].second; };
    CHECK(colour("note3") == 0xFFD98CFFu);  // the newest stands out
    CHECK(colour("note1") == 0xA8A08CFFu);
    CHECK(colour("note2") == 0xA8A08CFFu);
    b.reply("beastmaster.test_note three");  // the same again: once, last
    CHECK(box(b) == "two\nfour\nthree");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(box(b) == "");
}

namespace {
// Two commands for the tests: test_note tells the host an answer, test_news something that can wait.
void note_commands(BeastRig& b) {
    b.edit_main("local function now(world)\n\treturn saving.now or world:tick() / 60\nend\n",
                "emf.command(\"test_note\", \"<text>\", function(w, a) tell(w, emf.local_player(), table.concat(a, \" \")) end)\n"
                "emf.command(\"test_news\", \"<text>\", function(w, a) tell(w, emf.local_player(), table.concat(a, \" \"), true) end)\n");
}
// `word` over three rows of the box: it is read for 10 s.
std::string long_text(const std::string& word) {
    std::string t;
    while (t.size() < 140) t += (t.empty() ? "" : " ") + word;
    return t;
}
}  // namespace

TEST_CASE("notes: one long message at a time: news waits until the one before it was read, in the order it came") {
    BeastRig b({{"notes_at", "box"}});
    note_commands(b);
    b.reply("beastmaster.test_news " + long_text("first"));
    b.reply("beastmaster.test_news " + long_text("second"));
    b.reply("beastmaster.test_news third");
    b.seconds(5);
    CHECK(says(box(b), "first"));
    CHECK_FALSE(says(box(b), "second"));
    CHECK_FALSE(says(box(b), "third"));
    b.seconds(7);
    CHECK_FALSE(says(box(b), "first"));
    CHECK(says(box(b), "second"));
    CHECK_FALSE(says(box(b), "third"));
    b.seconds(13);
    CHECK(box(b) == "third");
}

TEST_CASE("notes: an answer never waits; long news it takes the place of comes again when it was not read yet") {
    BeastRig b({{"notes_at", "box"}});
    note_commands(b);
    b.reply("beastmaster.test_news " + long_text("news"));
    b.seconds(2);
    b.reply("beastmaster.test_note short");
    CHECK(says(box(b), "news"));  // a short one stands under it
    CHECK(says(box(b), "\nshort"));
    b.reply("beastmaster.test_note " + long_text("answer"));
    CHECK(says(box(b), "answer"));
    CHECK_FALSE(says(box(b), "news"));
    b.seconds(12);
    CHECK(says(box(b), "news"));
    CHECK_FALSE(says(box(b), "answer"));
    b.seconds(8);  // more than half of its time: read
    b.reply("beastmaster.test_note " + long_text("other"));
    b.seconds(13);
    CHECK(box(b) == "");
}

TEST_CASE("notes: news waits at the top of the screen too, and a new world forgets what waits") {
    BeastRig b;  // notes_at: top
    note_commands(b);
    b.reply("beastmaster.test_news one");
    b.reply("beastmaster.test_news two");
    b.seconds(2);
    CHECK(b.noted("one"));
    CHECK_FALSE(b.noted("two"));
    b.seconds(5);
    CHECK(b.noted("two"));
    b.reply("beastmaster.test_news three");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(20);
    CHECK_FALSE(b.noted("three"));
}

TEST_CASE("notes: four short news at once are all shown, each for its time, and then the box is empty") {
    BeastRig b({{"notes_at", "box"}});
    note_commands(b);
    const std::vector<std::string> words = {"one", "two", "three", "four"};
    for (const auto& w : words) b.reply("beastmaster.test_news " + w);
    std::set<std::string> seen;
    std::string before;
    int changes = 0;
    for (int s = 0; s < 40; ++s) {
        b.seconds(1);
        const std::string now = box(b);
        CHECK(std::count(now.begin(), now.end(), '\n') < 3);
        for (const auto& w : words)
            if (says(now, w)) seen.insert(w);
        changes += now != before;
        before = now;
    }
    CHECK(seen.size() == 4);
    CHECK(changes <= 6);
    CHECK(box(b) == "");
}

TEST_CASE("notes: at the start of a world its news come one after another, how things stand at home first") {
    BeastRig b({{"notes_at", "box"}, {"welcome", "1"}, {"tips", "1"}, {"natures", "1"}});
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nl 0x00000000000000aa Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "y 0x00000000000000aa 450 Fang\nb 0x00000000000000aa wolf 0 0 Pip\n"
                  "w 0x00000000000000aa 30.00 300.0,10.0,0.0 Pip\ng 0x00000000000000aa 0.5000 300.0,10.0,0.0 Tusk\n"
                  "q 300.0 10.0 0.0 -\nd 300.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    const std::vector<std::string> parts = {"Welcome back", "have a nature now", "milestone", "Not installed"};
    std::vector<std::string> order;
    for (int s = 0; s < 80; ++s) {
        b.seconds(1);
        const std::string now = box(b);
        CAPTURE(now);
        CHECK(std::count(now.begin(), now.end(), '\n') < 6);
        CHECK_FALSE((says(now, "milestone") && says(now, "Not installed")));
        for (const auto& p : parts)
            if (says(now, p) && std::find(order.begin(), order.end(), p) == order.end()) order.push_back(p);
    }
    CHECK(order == parts);
    CHECK(box(b) == "");
}

TEST_CASE("beastmaster: the feeding messages name the bait as the game's bag does, not by its internal name") {
    BeastRig b;
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 100, 100);
    b.r.fake.item_names[0x501] = "Food_T1_raw_bad_meat_LeanMeat";
    CHECK(b.reply("beastmaster.tame") == "The wolf is too strong: beat it below 25 % health, or feed it: choose Feed with Lean Meat in "
                                         "your bag.");
    CHECK(b.reply("beastmaster.feed") == "You offer the wolf some Lean Meat.");
    b.seconds(2);
    for (const auto& n : b.r.fake.notes) CHECK(n.find("Food_") == std::string::npos);
}

TEST_CASE("tips: a player with no beast near one that can be tamed hears once how, over a reload too") {
    BeastRig b({{"tips", "1"}});
    b.beast(500, kWolfGraph, 40, 0, kWildBeast, 100, 100);  // a wild wolf, 40 m away
    b.seconds(8);
    CHECK_FALSE(noted(b, "can be yours"));
    place(b.r.fake, 500, 10, 10, 0);
    b.seconds(8);
    CHECK(noted(b, "The wolf near you can be yours. Beat it below 25 % health and choose Tame on the beast wheel (F3), or "
                   "choose Feed 3 times with Lean Meat in your bag."));
    CHECK(b.saved().find("i 0x00000000000000aa nw") != std::string::npos);
    b.r.fake.notes.clear();
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(60);
    CHECK_FALSE(noted(b, "can be yours"));
}

TEST_CASE("tips: a first beast brings a tip once it was out 30 s, a second beast none; a player who had one before hears none") {
    BeastRig b({{"tips", "1"}});
    b.seconds(8);
    b.reply("beastmaster.give wolf");
    b.seconds(40);
    CHECK_FALSE(noted(b, "follows you and fights for you"));  // at home it follows nobody
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(20);
    CHECK_FALSE(noted(b, "follows you and fights for you"));
    b.seconds(20);
    CHECK(noted(b, "Wolf follows you and fights for you. Hold the beast wheel (F3) to call or dismiss it and to choose how it "
                   "fights. At a stable you give it talents."));
    b.r.fake.notes.clear();
    b.reply("beastmaster.give wolf");
    b.seconds(80);
    CHECK_FALSE(noted(b, "follows you and fights for you"));
    BeastRig c({{"tips", "1"}});
    write(c.data, "b 0x00000000000000aa wolf 0 0 Fang\n");
    c.r.fake.session = 2;
    fire_load(1);
    c.seconds(90);
    CHECK_FALSE(noted(c, "follows you and fights for you"));
}

TEST_CASE("tips: a pack beast is no first beast: the taming tip still comes, and it is not said to fight") {
    BeastRig b({{"tips", "1"}});
    write(b.data, "b 0x00000000000000aa packllama 0 1 Lily\ni 0x00000000000000aa n\n");
    b.spawnable(1);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(70);
    CHECK_FALSE(noted(b, "fights for you"));
    b.beast(500, kWolfGraph, 10, 0, kWildBeast, 100, 100);
    b.seconds(8);
    CHECK(noted(b, "The wolf near you can be yours."));
}

TEST_CASE("tips: the first beast's tip comes after a reload of the script too; the taming tip names the feeds the world asks for") {
    BeastRig b({{"tips", "1"}, {"feed_count", "5"}});
    b.beast(500, kWolfGraph, 10, 0, kWildBeast, 100, 100);
    b.seconds(8);
    CHECK(noted(b, "choose Feed 5 times with"));
    b.reply("beastmaster.give wolf");
    b.spawnable(2);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(5);
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(60);
    CHECK(noted(b, "Wolf follows you and fights for you."));
}

TEST_CASE("tips: with the setting off nobody hears any") {
    BeastRig b({{"tips", "0"}});
    b.beast(500, kWolfGraph, 10, 0, kWildBeast, 100, 100);
    b.seconds(20);
    CHECK_FALSE(noted(b, "can be yours"));
}

TEST_CASE("finds: a mushroom is found as Brown Mushrooms, not the game's Mushroom_brown") {
    BeastRig b({{"home_beasts", "0"}});
    b.r.fake.item_names[0x503] = "Food_T1_raw_mushroom_Mushroom_brown";
    write(b.data, "b 0x00000000000000aa bear 0 0 Bruno\n");  // finds berries, honey and mushrooms: here the last only
    b.r.fake.session = 2;
    fire_load(1);
    large_stable(b, 950, 10, 0, 0);
    b.seconds(32);
    next_dawn(b);
    CHECK(b.reply("beastmaster.finds").find("Brown Mushrooms") != std::string::npos);
}

TEST_CASE("jobs: a beast at home brings its own kind's things, or for one less a find what its owner asks for; kept with the world") {
    BeastRig b({{"home_beasts", "0"}});
    find_items(b);
    b.r.fake.item_names[0x504] = "Material_T1_Resin";
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa wolf 0 0 Old Hunt\nb 0x00000000000000aa packllama 0 0 Llama\n"
                  "b 0x00000000000000aa wolf 0 0 Pip\nw 0x00000000000000aa 30.00 - Pip\n");
    b.r.fake.session = 2;
    fire_load(1);
    large_stable(b, 950, 10, 0, 0);
    b.seconds(32);
    CHECK(b.reply("beastmaster.job Fang") == "Fang brings meat and hides, its own choice. Others: forage, gather.");
    CHECK(b.reply("beastmaster.job Fang gather") == "Fang brings wood and resin now: one less a find than what it is best at (hunt).");
    CHECK(b.saved().find("z 0x00000000000000aa gather Fang") != std::string::npos);
    CHECK(b.reply("beastmaster.job Fang swim").find("hunt, forage or gather") != std::string::npos);
    CHECK(b.reply("beastmaster.job Old Hunt").find("Old Hunt brings meat and hides") == 0);  // no order in its name
    CHECK(b.reply("beastmaster.job Llama") == "Llama brings wood and resin, its own choice. Others: hunt, forage.");
    CHECK(b.reply("beastmaster.job Pip gather") == "Pip is young: it brings something once it is grown.");
    b.r.fake.session = 3;  // over a reload
    fire_load(1);
    b.seconds(32);
    CHECK(b.reply("beastmaster.job Fang").find("Fang brings wood and resin") == 0);
    next_dawn(b);
    CHECK(b.reply("beastmaster.finds").find("found") != std::string::npos);
    CHECK(put_of(b, 0x504) == 3u);  // Fang: one less than the Llama's 2
    CHECK(put_of(b, 0x501) == 2u);  // Old Hunt: its own
    CHECK(b.reply("beastmaster.job Fang hunt") == "Fang brings meat and hides now, what it is best at.");
    CHECK(b.saved().find("\nz ") == std::string::npos);
}

TEST_CASE("own mode: a beast fights its own way whatever the others' mode, until it is with the others again; kept with the world") {
    BeastRig b;
    const std::string first = b.reply("beastmaster.mode");
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Old Passive\nb 0x00000000000000aa packllama 0 0 Llama\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(b.reply("beastmaster.mode Fang") == "Fang fights as the others (defending). Its own mode: passive, assist, defending or aggressive.");
    CHECK(b.reply("beastmaster.mode Fang Passive") == "Fang is passive: it ignores fights, takes half the damage and follows you (Attack still sends it).");
    CHECK(b.reply("beastmaster.mode Fang") == "Fang is passive: it ignores fights, takes half the damage and follows you (Attack still sends it).");
    CHECK(says(b.reply("beastmaster.mode Old Passive"), "Old Passive fights as the others"));  // no order in its name
    CHECK(says(b.reply("beastmaster.mode Fang sleepy"), "passive, assist, defending or aggressive"));
    CHECK(says(b.reply("beastmaster.mode Nobody passive"), "passive, assist, defending or aggressive"));
    CHECK(says(b.reply("beastmaster.mode Llama passive"), "never fights"));
    CHECK(b.reply("beastmaster.mode") == first + " Not Fang (passive).");
    CHECK(says(b.reply("beastmaster.mode aggressive"), "near you. Not Fang (passive)."));
    CHECK(says(b.saved(), "fm 0x00000000000000aa passive Fang"));
    b.r.fake.session = 3;  // over a reload
    fire_load(1);
    b.seconds(1);
    CHECK(says(b.reply("beastmaster.mode Fang"), "Fang is passive"));
    CHECK(says(b.reply("beastmaster.list"), "Fang - wolf, loyalty 1, at home, passive"));
    CHECK(b.reply("beastmaster.mode Fang pack") == "Fang fights as the others (aggressive).");
    CHECK_FALSE(says(b.saved(), "fm "));
    CHECK_FALSE(says(b.reply("beastmaster.mode"), "Not "));
}

TEST_CASE("own mode: of two beasts out only the aggressive one hunts, and only the one on assist follows the owner's hits") {
    BeastRig b({{"call_cooldown_s", "0"}});
    wolf_out(b);
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.loyalty Boar 10");  // two active slots
    b.reply("beastmaster.loyalty Wolf 10");
    out_at(b, "Boar", 1235, 0, 4);
    creature(b, 70, 0, 12, kSkeletonFoe);
    creature(b, 71, 0, 14, kVukahFoe);
    armed(b, 1234);
    armed(b, 1235);
    b.reply("beastmaster.mode Boar aggressive");
    b.seconds(2);
    CHECK(ordered(b, 1235) == 70u);
    CHECK(ordered(b, 1234) == 0u);
    CHECK(says(b.hud("out"), "Beasts (defending): Wolf (out), Boar (out, aggressive)"));
    b.reply("beastmaster.mode Boar assist");  // its hunt is over at once
    unpick(b, 1235);
    b.seconds(2);
    CHECK(ordered(b, 1235) == 0u);
    deliver(b.r.fake, "HitEvent", hit_event(1, 71));
    b.seconds(1);
    CHECK(ordered(b, 1235) == 71u);
    CHECK(ordered(b, 1234) == 0u);
    b.reply("beastmaster.attack");
    // all aggressive, but for the boar: it stays calm
    b.reply("beastmaster.mode Boar passive");
    b.reply("beastmaster.mode aggressive");
    unpick(b, 1235);
    b.seconds(2);
    CHECK(ordered(b, 1234) == 70u);
    component<ecs::SelectedTargets>(b.r.fake, 1235).targets[0].targetEntityId.id = 70;  // the game's own pick
    b.seconds(1);
    CHECK(ordered(b, 1235) == 0u);
}

TEST_CASE("own mode: a passive beast draws no monster, the others still do; a fighting one draws them in a passive pack") {
    RollRig b;
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1234, 0, 4);
    b.roll(0.99);  // a pick would be a beast
    b.reply("beastmaster.mode Boar passive");
    monster(b, 70, 6, 4, 1);
    b.seconds(2);
    CHECK(pick_of(b, 70) == 1);
    CHECK(switches(b, 70));
    b.reply("beastmaster.mode passive");
    b.reply("beastmaster.mode Boar defending");
    b.seconds(2);
    CHECK(pick_of(b, 70) == 1234);
    b.reply("beastmaster.mode Boar passive");  // held on it: the game's pick is back
    a_tenth(b);
    CHECK(switches(b, 70));
}

TEST_CASE("own mode: the button on a beast's card goes round the modes and back to the others'; none for a pack beast") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa packllama 0 0 Llama\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    at_stable(b);
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Mode: as the others (defending)"));
    for (const char* m : {"passive", "assist", "defending", "aggressive"}) {
        CAPTURE(m);
        click(b, "own_mode");
        CHECK(shows(shown(b), std::string("Mode: ") + m + " (its own)"));
    }
    click(b, "own_mode");
    CHECK(shows(shown(b), "Mode: as the others (defending)"));
    CHECK(shows(shown(b), "Fang fights as the others (defending)."));
    click(b, "beast.Llama");
    CHECK_FALSE(shows(shown(b), "Mode: "));
}

TEST_CASE("jobs: the button on a beast's card goes round the three; none with the setting off") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Brings meat and hides"));
    click(b, "job");
    CHECK(shows(shown(b), "Brings berries and honey"));
    CHECK(shows(shown(b), "Fang brings berries and honey now: one less a find"));
    click(b, "job");
    CHECK(shows(shown(b), "Brings wood and resin"));
    click(b, "job");
    CHECK(shows(shown(b), "Brings meat and hides"));
    BeastRig c({{"home_finds", "0"}});
    three_beasts(c);
    at_stable(c);
    press(c, kE);
    click(c, "beast.Fang");
    CHECK_FALSE(shows(shown(c), "Brings "));
    CHECK(c.reply("beastmaster.job Fang gather") == "Beasts at home find nothing (the setting is off).");
}

TEST_CASE("welcome: some seconds after a player came they hear how things stand at home, once; with nothing to say, nothing") {
    BeastRig b({{"welcome", "1"}});
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "b 0x00000000000000aa wolf 0 0 Pip\nw 0x00000000000000aa 30.00 300.0,10.0,0.0 Pip\n"
                  "g 0x00000000000000aa 0.5000 300.0,10.0,0.0 Fang\nq 300.0 10.0 0.0 -\nd 300.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(5);
    CHECK_FALSE(noted(b, "At home:"));  // the screen may still be loading
    b.seconds(12);
    CHECK(noted(b, "Welcome back. At home: Pip is grown in 30 game hours; Fang is training."));
    b.r.fake.notes.clear();
    b.seconds(90);
    CHECK_FALSE(noted(b, "At home:"));  // once
    for (const auto& [player, text] : b.r.fake.tells) CHECK(text.find("Welcome back") == std::string::npos);  // player 2 has none
    CHECK(b.reply("beastmaster.news") == "At home: Pip is grown in 30 game hours; Fang is training.");
    CHECK(b.reply("beastmaster.news", 2, 0xBB) == "All is quiet at home.");
}

TEST_CASE("welcome: what happened to a player's beasts while they were away is kept with the world and told when they come") {
    BeastRig b;  // the setting is off: news of this kind still comes
    write(b.data, "b 0x00000000000000cc wolf 0 0 Lone\ng 0x00000000000000cc 0.5000 10.0,10.0,0.0 Lone\nq 10.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(85);  // player 1, 10 m from it, sees no Training Grounds there: 45 s to load, 30 s unseen
    CHECK(b.saved().find("x 0x00000000000000cc Lone's Training Grounds is gone: it went back to the stable.") != std::string::npos);
    CHECK_FALSE(noted(b, "Lone"));
    add_player(b.r.fake, 3, 0xCC, 5, 10, 0);
    component<ecs::Level>(b.r.fake, 3).dataStorage[0] = 10;
    add_entity(b.r.fake, 3);
    b.seconds(40);
    int heard = 0;
    for (const auto& [player, text] : b.r.fake.tells)
        heard += player == 3 && text == "While you were away: Lone's Training Grounds is gone: it went back to the stable.";
    CHECK(heard == 1);
    CHECK(b.saved().find("\nx ") == std::string::npos);
}

TEST_CASE("welcome: news of a short absence (under a minute) are told on the return, without another welcome") {
    BeastRig b({{"welcome", "1"}});
    write(b.data, "b 0x00000000000000bb wolf 0 0 Lone\ng 0x00000000000000bb 0.5000 10.0,10.0,0.0 Lone\nq 10.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    const auto heard = [&](const std::string& what) {
        int n = 0;
        for (const auto& [player, text] : b.r.fake.tells) n += player == 2 && text.find(what) != std::string::npos;
        return n;
    };
    b.seconds(60);
    CHECK(heard("Welcome back. At home: Lone is training.") == 1);
    remove_entity(b.r.fake, 2);
    b.seconds(30);
    CHECK(b.saved().find("x 0x00000000000000bb Lone's Training Grounds is gone") != std::string::npos);
    add_player(b.r.fake, 2, 0xBB, 30, 10, 0);
    component<ecs::Level>(b.r.fake, 2).dataStorage[0] = 10;
    add_entity(b.r.fake, 2);
    b.seconds(20);
    CHECK(heard("While you were away: Lone's Training Grounds is gone") == 1);
    CHECK(heard("Welcome back") == 1);
}

TEST_CASE("welcome: the last three things missed are kept; a save with them loads and saves the same") {
    BeastRig b;
    std::string text = "s 1\nq 10.0 10.0 0.0 -\n";
    for (const char* n : {"Ada", "Bo", "Cy", "Dee"})
        text += std::string("b 0x00000000000000cc wolf 0 0 ") + n + "\ng 0x00000000000000cc 0.5000 10.0,10.0,0.0 " + n + "\n";
    write(b.data, text);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(85);
    for (int again = 0; again < 2; ++again) {
        const std::string s = b.saved();
        CAPTURE(s);
        CHECK(s.find("x 0x00000000000000cc Ada's") == std::string::npos);
        CHECK(s.find("x 0x00000000000000cc Bo's") != std::string::npos);
        CHECK(s.find("x 0x00000000000000cc Dee's") != std::string::npos);
        b.r.fake.session = 3 + again;
        fire_load(1);
        b.reply("beastmaster.give wolf");  // saves
        b.seconds(2);
    }
}

TEST_CASE("finds: only beasts whose owner is in the world find something; a name like \"2 Socks\" makes no Training Grounds") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 1 2 3 4\nb 0x00000000000000cc wolf 0 0 Lone\n");
    b.r.fake.session = 2;
    fire_load(1);
    large_stable(b, 950, 10, 0, 0);
    b.seconds(32);
    next_dawn(b);
    CHECK(b.saved().find("o 0x00000000000000aa 1 1 2 3 4") != std::string::npos);
    CHECK(b.saved().find("o 0x00000000000000cc") == std::string::npos);
    CHECK(b.saved().find("\nq ") == std::string::npos);
}

TEST_CASE("home: another player's pet: the beast turns to them and settles, but earns no point") {
    BeastRig b;
    with_offers(b.r.api);
    home_three(b);
    b.seconds(2);
    pet(b, 2, 1236);
    CHECK(asleep(b, 1236));
    CHECK(b.saved().find("Rex") != std::string::npos);
    CHECK(b.saved().find("y 0x00000000000000aa 1 Rex") == std::string::npos);
    bool told = false;
    for (const auto& [player, text] : b.r.fake.tells) told = told || (player == 2 && text.find("Rex enjoys it") != std::string::npos);
    CHECK(told);
}

TEST_CASE("home: at night the beasts at home rest the whole night, without strolls; in the morning they stroll again") {
    RollRig b;
    b.roll(0.0);  // the shortest scenes
    set_daytime(b.r.fake, 22.0);
    home_three(b);
    b.seconds(2);
    for (int i = 0; i < 6; ++i) {  // two minutes of night
        for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(asleep(b, id));
        b.seconds(20);
    }
    CHECK(b.reply("beastmaster.home").find("Fang: in the Large Stable at 10, 10, 0, sleeping") != std::string::npos);
    set_daytime(b.r.fake, 8.0);
    b.seconds(41);  // the rest under way ends (40 s at the most with these rolls): a stroll
    CHECK(awake(b, 1234));
}

TEST_CASE("home guards: at night they rest again only some seconds after the fight; one the game wakes gets up") {
    RollRig b;
    b.roll(0.0);
    set_daytime(b.r.fake, 22.0);
    home_three(b);
    b.seconds(2);
    REQUIRE(asleep(b, 1234));
    creature(b, 70, 14, 6, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1));
    b.seconds(2);
    REQUIRE(awake(b, 1234));
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;
    b.seconds(4);
    CHECK(awake(b, 1234));  // still calming down
    b.seconds(4);
    CHECK(asleep(b, 1234));
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).state = static_cast<AiState>(5);  // the game's AI moves on
    b.seconds(2);
    CHECK(b.reply("beastmaster.home").find("Fang: in the Large Stable at 10, 10, 0, strolling") != std::string::npos);
    b.seconds(7);
    CHECK(asleep(b, 1234));
}

// ---- Beastmaster for players who joined (mod messages, Lua 1.19: the beastmaster/ui channel) ----
namespace {
const Fake::NetCh& ui_channel(BeastRig& b) {
    const Fake::NetCh* found = nullptr;
    for (const auto& c : b.r.fake.net_channels)
        if (c.name == "beastmaster/ui") found = &c;
    REQUIRE(found != nullptr);
    return *found;
}
EmfNetFrom net_from(uint32_t player, uint64_t account) {
    EmfNetFrom f{};
    f.size = sizeof f;
    f.player = player;
    f.account = account;
    f.peer_version = 1;
    return f;
}
// A message from player `p`'s game to the server (the core's call, on the server world).
void from_player(BeastRig& b, uint32_t p, uint64_t account, const std::string& json) {
    const Fake::NetCh ch = ui_channel(b);
    const EmfNetFrom f = net_from(p, account);
    ch.def.on_server(kServer, &f, json.data(), static_cast<uint32_t>(json.size()), ch.def.user);
}
// A message from the server to this game (the core's call, on the client world).
void from_server(BeastRig& b, const std::string& json) {
    const Fake::NetCh ch = ui_channel(b);
    const EmfNetFrom f = net_from(0, 0);
    ch.def.on_player(kClient, &f, json.data(), static_cast<uint32_t>(json.size()), ch.def.user);
}
// The data of the messages sent to player `p` (0: to the server).
std::vector<std::string> sent_to(BeastRig& b, uint32_t p) {
    std::vector<std::string> out;
    for (const auto& m : b.r.fake.net_sent)
        if (m.channel == "beastmaster/ui" && m.player == p) out.push_back(m.data);
    return out;
}
// (without this game's language, which goes up once a session: lang_up)
std::vector<std::string> sent_up(BeastRig& b) {
    std::vector<std::string> out;
    for (const auto& m : sent_to(b, 0))
        if (m.find("\"t\":\"lang\"") == std::string::npos) out.push_back(m);
    return out;
}
std::vector<std::string> lang_up(BeastRig& b) {
    std::vector<std::string> out;
    for (const auto& m : sent_to(b, 0))
        if (m.find("\"t\":\"lang\"") != std::string::npos) out.push_back(m);
    return out;
}
// Takes the messages to player `p` (0: to the server) out of what was sent.
std::vector<std::string> take_sent(BeastRig& b, uint32_t p) {
    std::vector<std::string> out;
    auto& v = b.r.fake.net_sent;
    for (auto it = v.begin(); it != v.end();) {
        if (it->channel == "beastmaster/ui" && it->player == p) {
            out.push_back(it->data);
            it = v.erase(it);
        } else {
            ++it;
        }
    }
    return out;
}
// What the server sent player `p` arrives at this game (the rig is both).
void relay_down(BeastRig& b, uint32_t p) {
    for (const auto& m : take_sent(b, p)) from_server(b, m);
}
// What this game sent the server arrives there, from player `p`.
void relay_up(BeastRig& b, uint32_t p, uint64_t account) {
    for (const auto& m : take_sent(b, 0)) from_player(b, p, account, m);
}
// `n` steps of the client world alone (someone else's game: after 180 of them Beastmaster knows it joined one).
void client_steps(BeastRig& b, int n) {
    for (int i = 0; i < n; ++i) {
        b.r.fake.tick += 1;
        b.host->tick(kClient);
    }
}
// Presses `vk` on the client world: no server world stepped in the last second (the host sees a joined game).
// `keep`: still held afterwards (the test lets go: g_held[vk] = false).
void press_client(BeastRig& b, uint32_t vk, bool keep = false) {
    b.host->set_key_reader([](uint32_t k) { return g_held[k]; });
    Sleep(1100);
    g_held[vk] = true;
    b.r.fake.tick += 1;
    b.host->tick(kClient);
    if (keep) return;
    g_held[vk] = false;
    b.r.fake.tick += 1;
    b.host->tick(kClient);
}
bool has_part(const std::vector<std::string>& messages, const std::string& a, const std::string& c = "") {
    for (const auto& m : messages)
        if (m.find(a) != std::string::npos && m.find(c) != std::string::npos) return true;
    return false;
}
// Player 2 (at 30, 10, 0, looking along +z) tames a beaten wolf 5 m in front of them: "You tamed a wolf: Wolf".
void tame_for_player2(BeastRig& b) {
    b.look(2, 30, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 30, 5, kWildBeast, 20, 100);
    REQUIRE(b.reply("beastmaster.tame", 2, 0xBB).find("Taming") != std::string::npos);
    b.seconds(4);
}
// Player 2's beasts (0xBB): Grey (wolf, active), Tusk (boar); player 1's Fang (wolf, active); the world has a stable.
void joined_beasts(BeastRig& b) {
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000bb wolf 0 0 Grey\n"
                  "b 0x00000000000000bb boar 0 0 Tusk\na 0x00000000000000aa Fang\na 0x00000000000000bb Grey\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
}
}  // namespace

TEST_CASE("beastmaster net: the ui channel is beastmaster/ui, version 1, both ways, up to 16384 bytes") {
    BeastRig b({}, true);
    const auto& ch = ui_channel(b);
    CHECK(ch.def.version == 1u);
    CHECK(ch.def.flags == (EMF_NET_TO_SERVER | EMF_NET_TO_PLAYERS));
    CHECK(ch.def.max_size == 16384u);
    CHECK(ch.def.on_server != nullptr);
    CHECK(ch.def.on_player != nullptr);
}

TEST_CASE("beastmaster net: news for a joined player whose game has the channel goes as a note message, not a chat line; another version gets the chat line") {
    for (uint32_t version : {1u, 4u}) {
        CAPTURE(version);
        BeastRig b({}, true);
        b.r.fake.net_peer_version = version;
        tame_for_player2(b);
        CHECK(has_part(sent_to(b, 2), "\"t\":\"note\"", "You tamed a wolf: Wolf") == (version == 1));
        CHECK(told(b, 2, "You tamed a wolf") == (version != 1));
    }
}

TEST_CASE("beastmaster net: the joined player's game shows the server's note on screen") {
    BeastRig b({}, true);
    from_server(b, R"({"t":"note","text":"Grey reached loyalty 3: a talent point to spend at a stable."})");
    CHECK(b.noted("Grey reached loyalty 3"));
}

TEST_CASE("beastmaster net: messages from a player's game that are not Beastmaster's are dropped, logged once, and the mod runs on") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    for (const char* bad : {"not json", "[1,2]", R"({"t":5})", R"({"t":"dance"})", R"({"t":"click","n":"x","key":{}})",
                            R"({"t":"pick","seq":[],"i":"one"})", R"({"t":"stables","list":"none"})"})
        from_player(b, 2, 0xBB, bad);
    from_player(b, 2, 0xAA, R"({"t":"wheel"})");  // another account than player 2's: ignored
    CHECK(b.host->status("beastmaster") == "running");
    CHECK(logged("beastmaster/ui"));
    CHECK(sent_to(b, 2).empty());
}

namespace {
// An event on the window this game opened for the server's Beasts window (its events on the client world).
void client_click(BeastRig& b, const std::string& key, uint32_t kind = EMF_UI_CLICK) {
    REQUIRE(!b.r.fake.windows.empty());
    const Fake::Win w = b.r.fake.windows.back();
    EmfUiEvent e{};
    e.size = sizeof e;
    e.kind = kind;
    e.window = w.id.c_str();
    e.key = key.c_str();
    e.from_key = "";
    e.reason = EMF_UI_BY_PLAYER;
    w.cb(kClient, &e, w.user);
}
// Player 2 presses E at the marked stable 960 (at_stable): the server's answer is in sent_to(b, 2).
Fake::Off joined_at_stable(BeastRig& b) {
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    joined_beasts(b);
    at_stable(b);
    Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 2, 960, o.user);
    return o;
}
}  // namespace

TEST_CASE("beastmaster net: E at a stable opens the Beasts window on a joined player's game; their clicks act on the server and it is drawn again") {
    BeastRig b({}, true);
    joined_at_stable(b);
    CHECK(b.r.fake.windows.empty());  // not the host's window
    CHECK_FALSE(told(b, 2, "/beastmaster active"));
    REQUIRE(sent_to(b, 2).size() == 1u);
    const std::string win = sent_to(b, 2)[0];
    CHECK(win.find("\"t\":\"win\"") != std::string::npos);
    CHECK(win.find("\"open\":true") != std::string::npos);
    CHECK(win.find("Stable 1/8") != std::string::npos);  // Tusk: the active Grey is in its slot
    relay_down(b, 2);
    REQUIRE(b.r.fake.windows.size() == 1u);
    const Fake::Win w = b.r.fake.windows.back();
    CHECK(w.id == "beastmaster.stable");
    CHECK(w.kind == EMF_WORLD_CLIENT);
    CHECK(w.close_key == kE);
    CHECK(text_at(w, "active.1") == "Grey");
    CHECK(text_at(w, "beast.Tusk") == "Tusk (boar, loyalty 1, at home)");
    client_click(b, "beast.Tusk");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE(!b.r.fake.window_updates.empty());
    CHECK(shows(b.r.fake.window_updates.back(), "Tusk"));
    CHECK(shows(b.r.fake.window_updates.back(), "Talents: "));
    client_click(b, "make_active");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    CHECK(shows(b.r.fake.window_updates.back(), "Tusk is active."));
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("Tusk - boar, loyalty 1, at home, active") != std::string::npos);
}

TEST_CASE("beastmaster net: the picture on a joined player's beast tab comes from their own game, by name") {
    BeastRig b({}, true);
    with_images(b.r.api);
    joined_at_stable(b);
    relay_down(b, 2);
    client_click(b, "beast.Grey");
    relay_up(b, 2, 0xBB);
    REQUIRE(sent_to(b, 2).size() == 1u);
    CHECK(sent_to(b, 2)[0].find("\"portrait\":\"wolf\"") != std::string::npos);
    CHECK(sent_to(b, 2)[0].find("\"image\"") == std::string::npos);
    CHECK(b.r.fake.images_loaded.empty());  // the server draws no picture
    relay_down(b, 2);
    CHECK(image_row(b.r.fake.window_updates.back()) >= 0);
    CHECK(b.r.fake.images_loaded == std::vector<std::string>{"portrait:beastmaster.wolf"});
    from_server(b, R"({"t":"win","n":1,"title":"Beasts","rows":[{"heading":"X"},{"portrait":"../x","height":6,"fps":8}]})");
    CHECK(image_row(b.r.fake.window_updates.back()) < 0);
    CHECK(shows(b.r.fake.window_updates.back(), "X"));
    CHECK(b.r.fake.images_loaded.size() == 1u);
}

TEST_CASE("beastmaster net: the server draws a joined player's window again only when what it shows changed; a closed one is forgotten") {
    BeastRig b({}, true);
    Fake::Off o = joined_at_stable(b);
    relay_down(b, 2);
    b.seconds(3);
    CHECK(sent_to(b, 2).empty());
    REQUIRE(b.reply("beastmaster.rename Grey Ash", 2, 0xBB).find("now called Ash") != std::string::npos);
    b.seconds(1);
    REQUIRE(sent_to(b, 2).size() == 1u);
    CHECK(sent_to(b, 2)[0].find("\"Ash\"") != std::string::npos);  // its slot
    CHECK(sent_to(b, 2)[0].find("Grey") == std::string::npos);
    CHECK(sent_to(b, 2)[0].find("\"open\"") == std::string::npos);
    relay_down(b, 2);
    client_click(b, "", EMF_UI_CLOSED);
    REQUIRE(has_part(sent_up(b), "\"t\":\"closed\""));
    relay_up(b, 2, 0xBB);
    b.reply("beastmaster.rename Ash Grey", 2, 0xBB);
    b.seconds(2);
    CHECK(sent_to(b, 2).empty());  // forgotten: nothing more drawn
    o.cb(kServer, 2, 960, o.user);
    REQUIRE(sent_to(b, 2).size() == 1u);
    CHECK(sent_to(b, 2)[0].find("\"open\":true") != std::string::npos);
    CHECK(sent_to(b, 2)[0].find("\"n\":2") != std::string::npos);
}

TEST_CASE("beastmaster net: a click from a window opened before the player left or the world loaded again does nothing") {
    BeastRig b({}, true);
    Fake::Off o = joined_at_stable(b);
    relay_down(b, 2);
    remove_entity(b.r.fake, 2);  // player 2 leaves ...
    b.seconds(2);
    add_player(b.r.fake, 2, 0xBB, 30, 10, 0);  // ... and comes back
    add_entity(b.r.fake, 2);
    b.seconds(1);
    client_click(b, "beast.Tusk");
    relay_up(b, 2, 0xBB);
    CHECK(sent_to(b, 2).empty());
    o.cb(kServer, 2, 960, o.user);  // a window again; Tusk's tab; then the world loads again under it
    relay_down(b, 2);
    client_click(b, "beast.Tusk");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE(shows(b.r.fake.window_updates.back(), "Talents: "));
    b.r.fake.session = 3;
    fire_load(1);
    b.seconds(1);
    client_click(b, "make_active");
    relay_up(b, 2, 0xBB);
    CHECK(sent_to(b, 2).empty());
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("Tusk - boar, loyalty 1, at home, active") == std::string::npos);
}

TEST_CASE("beastmaster net: when the window cannot be sent, the joined player gets the stable's chat commands") {
    BeastRig b({}, true);
    b.r.fake.net_ok = false;  // the core refuses (too large, over the rate, the game said bye)
    joined_at_stable(b);
    CHECK(told(b, 2, "/beastmaster active"));
    b.r.fake.net_sent.clear();
    b.r.fake.net_ok = true;
    b.seconds(2);
    CHECK(sent_to(b, 2).empty());  // no window is held for them
}

namespace {
// A stables report from a player's game: one entry of `model` at (x, y, z), not turned.
std::string report_of(const char* model, double x, double y, double z) {
    char buf[320];
    std::snprintf(buf, sizeof buf,
                  R"({"t":"stables","list":[{"m":"%s","x":%.2f,"y":%.2f,"z":%.2f,"q":{"x":0.0,"y":0.0,"z":0.0,"w":1.0}}]})",
                  model, x, y, z);
    return buf;
}
bool listed(BeastRig& b, const std::string& part) { return b.reply("beastmaster.stable list").find(part) != std::string::npos; }
}  // namespace

TEST_CASE("beastmaster net: a joined player's game reports the stables it sees after its first 30 s, and again only when they change") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    stable_prop(b, 950, 10, 10, 0);  // the client world shows the bed's model
    client_steps(b, 181 + 25 * 60);
    CHECK(sent_up(b).empty());  // still settling
    client_steps(b, 10 * 60);
    REQUIRE(sent_up(b).size() == 1u);
    CHECK(sent_up(b)[0].find("\"t\":\"stables\"") != std::string::npos);
    CHECK(sent_up(b)[0].find("\"m\":\"daeb81bb-8398-4128-9107-c75b2e3e7d5b\"") != std::string::npos);
    client_steps(b, 20 * 60);
    CHECK(sent_up(b).size() == 1u);  // nothing changed
    remove_entity(b.r.fake, 950);
    client_steps(b, 10 * 60);
    REQUIRE(sent_up(b).size() == 2u);  // the bed is gone: an empty list
    CHECK(sent_up(b)[1].find("daeb81bb") == std::string::npos);
}

TEST_CASE("beastmaster net: a stable a joined player reports near a flame altar counts, gets its prompt and is kept with the world") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 960, 10, 10, 0, nullptr);  // a dedicated server: the entity, no render model
    b.seconds(31);                             // a search found the altar
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));
    CHECK(listed(b, "1. Animal bed at 10, 10, 0, seen by a player's game"));
    b.seconds(31);
    CHECK(offers_on(b, 960) >= 1u);
    CHECK(b.saved().find("r 10.00 10.00 0.00 daeb81bb-8398-4128-9107-c75b2e3e7d5b") != std::string::npos);
    CHECK(b.saved().find("s 1") == std::string::npos);  // an animal bed: nobody uses it as a stable yet
    CHECK(logged("stables reported by 0x00000000000000bb: 1 seen, 1 added, 0 gone"));
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(listed(b, "1. Animal bed at 10, 10, 0, seen by a player's game"));
}

TEST_CASE("beastmaster net: a Large Stable a joined player's game reports is a home: their beasts at home show up in it") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 960, 35, 10, 0, nullptr);
    homes_ready(b, 3);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kLargeOwnStableModel, 35, 10, 0));
    b.seconds(5);
    CHECK(b.reply("beastmaster.home", 2, 0xBB).find("Tusk: in the Large Stable at 35, 10, 0") != std::string::npos);
}

TEST_CASE("beastmaster net: a reported stable far from every flame altar waits until a search finds one") {
    BeastRig b({}, true);
    stable_prop(b, 960, 10, 10, 0, nullptr);
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));
    CHECK(b.reply("beastmaster.stable list").rfind("No stable in this world yet", 0) == 0);
    flame_altar(b, 900, 0, 0);
    b.seconds(31);
    CHECK(listed(b, "1. Animal bed at 10, 10, 0, seen by a player's game"));
}

TEST_CASE("beastmaster net: a reported stable is gone only when a game within 40 m of it no longer reports it") {
    BeastRig b({}, true);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 960, 10, 10, 0, nullptr);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));  // player 2 at (30, 10, 0): 20 m from it
    REQUIRE(listed(b, "seen by a player's game"));
    place(b.r.fake, 2, 300, 10, 0);
    b.seconds(3);  // (a player's reports count at most one every 2 s)
    from_player(b, 2, 0xBB, R"({"t":"stables","list":{}})");
    CHECK(listed(b, "seen by a player's game"));  // too far to see it
    place(b.r.fake, 2, 30, 10, 0);
    b.seconds(3);
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[]})");
    CHECK(b.reply("beastmaster.stable list").rfind("No stable in this world yet", 0) == 0);
    b.seconds(1);
    CHECK(b.saved().find("r 10.00") == std::string::npos);
}

TEST_CASE("beastmaster net: of a report, at most 32 entries are looked at and unknown models or bad numbers are skipped") {
    BeastRig b({}, true);
    flame_altar(b, 900, 0, 0);
    b.seconds(31);
    std::string list;
    for (int i = 0; i < 40; ++i) {
        const bool bad_model = i == 1 || i == 3 || i == 5 || i == 7 || i == 9;
        char e[200];
        if (i == 11)
            std::snprintf(e, sizeof e, R"({"m":"%s","x":"ten","y":10.0,"z":0.0})", kStableModel);
        else
            std::snprintf(e, sizeof e, R"({"m":"%s","x":%d.0,"y":10.0,"z":0.0})", bad_model ? "not-a-model" : kStableModel, 2 * i);
        list += (list.empty() ? "" : ",") + std::string(e);
    }
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[)" + list + "]}");
    b.seconds(1);
    const std::string saved = b.saved();  // (the list command's reply holds at most 1023 bytes: count the saved ones)
    size_t kept = 0;
    for (size_t at = saved.find("r "); at != std::string::npos; at = saved.find("\nr ", at + 1)) ++kept;
    CHECK(kept == 26u);
    CHECK(saved.find("not-a-model") == std::string::npos);
    CHECK(saved.find("r 64.00 ") == std::string::npos);  // entry 32: not looked at
}

TEST_CASE("beastmaster net: on the host, a reported stable the host's own game no longer shows within 40 m is gone, but not in its first 30 s") {
    BeastRig b({}, true);
    flame_altar(b, 900, 0, 0);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));
    REQUIRE(listed(b, "seen by a player's game"));
    auto step_both = [&](int secs) {  // the host's client world shows no bed there
        for (int i = 0; i < secs * 60; ++i) {
            b.host->tick(kClient);
            b.r.fake.tick += 1;
            b.host->tick(kServer);
        }
    };
    step_both(20);
    CHECK(listed(b, "seen by a player's game"));
    step_both(20);
    CHECK(b.reply("beastmaster.stable list").rfind("No stable in this world yet", 0) == 0);
}

TEST_CASE("beastmaster net: the E key on a joined player's game asks the server only near a stable it sees; the server opens the window only at one without the prompt") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    stable_prop(b, 950, 0, 10, 3);  // the client world shows a bed 3 m from this game's player (1, at the origin)
    client_steps(b, 181 + 6 * 60);
    press_client(b, kE);
    CHECK(has_part(sent_up(b), "\"t\":\"open\""));
    take_sent(b, 0);
    place(b.r.fake, 950, 0, 10, 30);
    client_steps(b, 6 * 60);
    press_client(b, kE);
    CHECK_FALSE(has_part(sent_up(b), "\"t\":\"open\""));

    BeastRig c({}, true);  // the server: player 2 looks at a marked prop 3 m in front of them
    c.r.fake.net_peer_version = 1;
    joined_beasts(c);
    stable_prop(c, 960, 30, 10, 3, nullptr);
    c.look(2, 30, 11.5, 0, 0);
    REQUIRE(c.reply("beastmaster.stable mark", 2, 0xBB).rfind("Marked: ", 0) == 0);
    from_player(c, 2, 0xBB, R"({"t":"open"})");
    REQUIRE(sent_to(c, 2).size() == 1u);
    CHECK(sent_to(c, 2)[0].find("\"open\":true") != std::string::npos);

    BeastRig d({}, true);  // the game's prompt is there: the prompt opens it, the E key does nothing
    d.r.fake.net_peer_version = 1;
    with_offers(d.r.api);
    joined_beasts(d);
    stable_prop(d, 960, 30, 10, 3, nullptr);
    d.look(2, 30, 11.5, 0, 0);
    REQUIRE(d.reply("beastmaster.stable mark", 2, 0xBB).rfind("Marked: ", 0) == 0);
    component<ecs::InteractionOfferRuntime>(d.r.fake, 960);
    from_player(d, 2, 0xBB, R"({"t":"open"})");
    CHECK(sent_to(d, 2).empty());
}

namespace {
// The 1-based place of `label` in a wheel message's "labels" list, or -1.
int label_index(const std::string& msg, const std::string& label) {
    const size_t start = msg.find("\"labels\":[");
    if (start == std::string::npos) return -1;
    const size_t end = msg.find(']', start);
    const std::string list = msg.substr(start + 10, end - start - 10);
    int i = 0;
    for (size_t at = 0; at < list.size();) {
        const size_t q1 = list.find('"', at);
        if (q1 == std::string::npos) break;
        const size_t q2 = list.find('"', q1 + 1);
        ++i;
        if (list.substr(q1 + 1, q2 - q1 - 1) == label) return i;
        at = q2 + 1;
    }
    return -1;
}
std::string pick_json(int seq, int i, const std::string& label) {
    return "{\"t\":\"pick\",\"seq\":" + std::to_string(seq) + ",\"i\":" + std::to_string(i) + ",\"label\":\"" + label + "\"}";
}
}  // namespace

TEST_CASE("beastmaster net: the wheel key on a joined player's game asks the server for the items and opens the wheel with them; a pick runs on the server for that player") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    b.spawnable(1);
    press_client(b, VK_F3, /*keep=*/true);
    REQUIRE(sent_up(b).size() == 1u);
    CHECK(sent_up(b)[0].find("\"t\":\"wheel\"") != std::string::npos);
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE(b.r.fake.wheels.size() == 1u);
    const auto w = b.r.fake.wheels[0];
    CHECK(w.hold == VK_F3);
    const int grey = index_of(w.items, "Call Grey");
    REQUIRE(grey >= 0);
    CHECK(index_of(w.items, "Call Fang") < 0);  // the host's beast is not on player 2's wheel
    CHECK(index_of(w.items, "Call Tusk") < 0);  // stored: not on the wheel
    w.cb(kClient, grey, w.user);
    g_held[VK_F3] = false;
    relay_up(b, 2, 0xBB);
    REQUIRE(b.r.fake.spawns.size() == 1u);
    CHECK(has_part(sent_to(b, 2), "\"t\":\"note\"", "Grey the wolf comes"));
}

TEST_CASE("beastmaster net: wheel items that arrive after the key was let go, or a second time, open no wheel") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    press_client(b, VK_F3);  // let go at once
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    CHECK(b.r.fake.wheels.empty());
    press_client(b, VK_F3, /*keep=*/true);
    relay_up(b, 2, 0xBB);
    const auto items = take_sent(b, 2);
    REQUIRE(items.size() == 1u);
    from_server(b, items[0]);
    from_server(b, items[0]);  // the same answer again
    CHECK(b.r.fake.wheels.size() == 1u);
    g_held[VK_F3] = false;
}

TEST_CASE("beastmaster net: a pick for a wheel the server did not send, or with another label, does nothing") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    b.spawnable(1);
    from_player(b, 2, 0xBB, R"({"t":"wheel"})");
    const auto items = take_sent(b, 2);
    REQUIRE(items.size() == 1u);
    const int grey = label_index(items[0], "Call Grey (wolf)");
    REQUIRE(grey > 1);
    from_player(b, 2, 0xBB, pick_json(99, grey, "Call Grey (wolf)"));  // another wheel
    from_player(b, 2, 0xBB, pick_json(1, 1, "Call Grey (wolf)"));      // the label is not the one shown there
    from_player(b, 1, 0xAA, pick_json(1, grey, "Call Grey (wolf)"));   // another player
    CHECK(b.r.fake.spawns.empty());
    from_player(b, 2, 0xBB, pick_json(1, grey, "Call Grey (wolf)"));
    CHECK(b.r.fake.spawns.size() == 1u);
    from_player(b, 2, 0xBB, pick_json(1, grey, "Call Grey (wolf)"));  // used up
    CHECK(b.r.fake.spawns.size() == 1u);
}

TEST_CASE("beastmaster net: without Beastmaster on the server the wheel key says to use the chat and sends nothing") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 0;
    press_client(b, VK_F3);
    CHECK(b.noted("No Beastmaster answers on this server: your beasts wait in your own world."));
    CHECK(sent_up(b).empty());
}

TEST_CASE("beastmaster net: a joined player's game shows their beast line and counts rests down itself; the server sends it only when it changes") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    write(b.data, "b 0x00000000000000bb wolf 80 0 Grey\n");  // resting 80 s
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    REQUIRE(sent_to(b, 2).size() == 1u);
    CHECK(sent_to(b, 2)[0].find("\"t\":\"line\"") != std::string::npos);
    CHECK(sent_to(b, 2)[0].find("\"state\":\"rest\"") != std::string::npos);
    relay_down(b, 2);  // the client keeps rest 80 from now
    b.seconds(5);
    CHECK(sent_to(b, 2).empty());  // the countdown alone sends nothing
    client_steps(b, 181 + 60);     // 300 + 241 ticks since it came: 80 - 9.02 s
    CHECK(b.hud("out") == "Beasts (defending): Grey (rests 1:10)");
    client_steps(b, 10 * 60);  // 80 - 19.02 s
    CHECK(b.hud("out") == "Beasts (defending): Grey (rests 1:00)");
}

TEST_CASE("beastmaster net (1.23): a joined player's line says why their beasts stepped aside; a reason it does not know is left out") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    from_server(b, R"({"t":"line","head":"Beasts (defending): ","parts":[{"name":"Grey","state":"aside","why":"air"},)"
                   R"({"name":"Tusk","state":"aside","why":"near"},{"name":"Fang","state":"aside","why":"later"}]})");
    client_steps(b, 181);
    CHECK(b.hud("out") == "Beasts (defending): Grey (aside, in the air), Tusk (aside, a player builds near), Fang (aside)");
}

TEST_CASE("beastmaster net: the line goes away on a joined player's game when the server no longer answers") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    write(b.data, "b 0x00000000000000bb wolf 80 0 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    relay_down(b, 2);
    client_steps(b, 181 + 60);
    REQUIRE(b.hud("out").find("Grey (rests") != std::string::npos);
    b.r.fake.net_peer_version = 0;  // another server, or it left
    client_steps(b, 60);
    CHECK(b.hud("out") == "");
}

TEST_CASE("beastmaster net: a server's note shows in the box on a joined player's game and goes when its time is up") {
    BeastRig b({{"notes_at", "box"}}, true);
    b.r.fake.net_peer_version = 1;
    client_steps(b, 181);
    from_server(b, R"({"t":"note","text":"Grey reached loyalty 3: a talent point to spend at a stable."})");
    client_steps(b, 60);
    CHECK(box(b) == "Grey reached loyalty 3: a talent point to spend at a stable.");
    client_steps(b, 60 * 7);
    CHECK(box(b) == "");
}

TEST_CASE("beastmaster net: a server's news waits on a joined player's screen until the long message before it was read") {
    BeastRig b({{"notes_at", "box"}}, true);
    b.r.fake.net_peer_version = 1;
    client_steps(b, 181);
    from_server(b, R"({"t":"note","text":")" + long_text("first") + R"(","news":true})");
    from_server(b, R"({"t":"note","text":")" + long_text("second") + R"(","news":true})");
    client_steps(b, 60);
    CHECK(says(box(b), "first"));
    CHECK_FALSE(says(box(b), "second"));
    client_steps(b, 60 * 11);
    CHECK(says(box(b), "second"));
}

TEST_CASE("beastmaster: beastmaster.as runs a player's word as that player from the console; from the chat it is refused") {
    BeastRig b;
    CHECK(b.reply("beastmaster.as #2 give wolf") == "added Wolf (wolf) to your collection");
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("1. Wolf - wolf") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("no beasts") != std::string::npos);  // not the host's
    CHECK(b.reply("beastmaster.as #2 list").find("1. Wolf - wolf") != std::string::npos);
    CHECK(b.reply("beastmaster.as 2 list").find("1. Wolf - wolf") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("no beasts") != std::string::npos);  // the console is the host's again
    CHECK(b.reply("beastmaster.as #3 list") == "No player #3 in the world.");
    CHECK(b.reply("beastmaster.as 77 list") == "No player with entity 77.");
    CHECK(b.reply("beastmaster.as #2 give wolf", 2, 0xBB) == "beastmaster.as is for the host's or the server's console");
    CHECK(b.reply("beastmaster.list", 2, 0xBB).find("2. ") == std::string::npos);
}

TEST_CASE("beastmaster net: the host's own beast line goes when they join a server without Beastmaster") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 80 0 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    REQUIRE(b.hud("out").find("Grey (rests") != std::string::npos);
    client_steps(b, 181 + 60);  // the server's Beastmaster never answers here
    CHECK(b.hud("out").empty());
}

TEST_CASE("beastmaster net: beastmaster.as #k open opens a joined player's Beasts window on their game") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    CHECK(b.reply("beastmaster.as #2 open Grey") == "Opened the Beasts window on that player's game.");
    REQUIRE(sent_to(b, 2).size() == 1u);  // opened on Grey's tab (one message)
    CHECK(has_part(sent_to(b, 2), "\"open\":true", "Talents: "));
    b.r.fake.net_peer_version = 0;
    CHECK(b.reply("beastmaster.as #2 open").rfind("That player's game has no Beastmaster window", 0) == 0);
}

// ---- after the final review ----
namespace {
// The reported stables kept with the world ("r" lines in the saved data).
size_t r_lines(const std::string& saved) {
    size_t n = saved.rfind("r ", 0) == 0 ? 1 : 0;
    for (size_t at = saved.find("\nr "); at != std::string::npos; at = saved.find("\nr ", at + 1)) ++n;
    return n;
}
size_t log_count(BeastRig& b, const std::string& part) {
    size_t n = 0;
    for (const auto& l : b.r.fake.log) n += l.find(part) != std::string::npos;
    return n;
}
// A stables report of the beds at `points` (x, z; y 10).
std::string report_points(const std::vector<std::pair<double, double>>& points) {
    std::string list;
    for (const auto& [x, z] : points) {
        char e[160];
        std::snprintf(e, sizeof e, R"({"m":"%s","x":%.2f,"y":10.0,"z":%.2f})", kStableModel, x, z);
        list += (list.empty() ? "" : ",") + std::string(e);
    }
    return R"({"t":"stables","list":[)" + list + "]}";
}
}  // namespace

TEST_CASE("beastmaster net: a player's game cannot grow the reported stables without end: at most 64 are kept") {
    BeastRig b({}, true);
    flame_altar(b, 900, 100, 0);  // a base 70 m from player 2 (at 30, 10, 0): nothing there is within their 40 m
    b.seconds(31);
    for (int r = 0; r < 10; ++r) {  // 10 reports of 32 new beds each
        std::vector<std::pair<double, double>> points;
        for (int i = 0; i < 32; ++i) points.push_back({90.0 + 2.0 * (i % 8), -40.0 + 2.0 * (r * 4 + i / 8)});
        from_player(b, 2, 0xBB, report_points(points));
        b.seconds(3);
    }
    CHECK(r_lines(b.saved()) == 64u);
    CHECK(log_count(b, "64") >= 1u);
}

TEST_CASE("beastmaster net: a stable reported far from the player whose game reports it is not taken") {
    BeastRig b({}, true);
    flame_altar(b, 900, 200, 0);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 210, 10, 0));  // 180 m from player 2 at (30, 10, 0)
    b.seconds(1);
    CHECK(r_lines(b.saved()) == 0u);
    place(b.r.fake, 2, 200, 10, 0);
    b.seconds(3);
    from_player(b, 2, 0xBB, report_of(kStableModel, 210, 10, 0));
    b.seconds(1);
    CHECK(r_lines(b.saved()) == 1u);
}

TEST_CASE("beastmaster net: a player's stables reports count at most one every 2 s") {
    BeastRig b({}, true);
    flame_altar(b, 900, 0, 0);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));
    from_player(b, 2, 0xBB, report_points({{10, 0}, {14, 0}}));  // at once: not taken
    b.seconds(1);
    CHECK(r_lines(b.saved()) == 1u);
    b.seconds(2);
    from_player(b, 2, 0xBB, report_points({{10, 0}, {14, 0}}));
    b.seconds(1);
    CHECK(r_lines(b.saved()) == 2u);
}

TEST_CASE("beastmaster net: a full report (its 32 nearest) removes no stable beyond the farthest one it lists") {
    BeastRig b({}, true);
    flame_altar(b, 900, 5, 4);
    b.seconds(31);
    std::vector<std::pair<double, double>> beds;  // 40 beds, 2 m apart
    for (int i = 0; i < 40; ++i) beds.push_back({2.0 * (i % 8), 2.0 * (i / 8)});
    auto nearest = [&](double px, double pz) {
        auto v = beds;
        std::sort(v.begin(), v.end(), [&](const auto& a, const auto& c) {
            return std::hypot(a.first - px, a.second - pz) < std::hypot(c.first - px, c.second - pz);
        });
        v.resize(32);
        return v;
    };
    place(b.r.fake, 2, -10, 10, 4);
    from_player(b, 2, 0xBB, report_points(nearest(-10, 4)));
    b.seconds(3);
    place(b.r.fake, 2, 24, 10, 4);
    from_player(b, 2, 0xBB, report_points(nearest(24, 4)));
    b.seconds(3);
    REQUIRE(r_lines(b.saved()) == 40u);
    place(b.r.fake, 2, -10, 10, 4);
    from_player(b, 2, 0xBB, report_points(nearest(-10, 4)));  // the same 32 again: the other 8 are farther
    b.seconds(1);
    CHECK(r_lines(b.saved()) == 40u);
}

TEST_CASE("beastmaster net: unknown kinds of messages write one log line however many come") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    for (int i = 0; i < 50; ++i) from_player(b, 2, 0xBB, "{\"t\":\"kind" + std::to_string(i) + "\"}");
    CHECK(log_count(b, "an unknown kind") == 1u);
}

TEST_CASE("beastmaster net: after a session ends and the clock goes back (a restarted server), the game searches and reports again") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    stable_prop(b, 950, 10, 10, 0);
    client_steps(b, 181 + 35 * 60);
    REQUIRE(sent_up(b).size() == 1u);
    b.r.fake.net_peer_version = 0;  // the session ends ...
    client_steps(b, 60);
    b.r.fake.tick -= 2000;          // ... and the next server's clock is behind
    b.r.fake.net_peer_version = 1;
    client_steps(b, 36 * 60);
    CHECK(sent_up(b).size() == 2u);
}

TEST_CASE("beastmaster net: after a jump of 100 m or more (fast travel) the game waits 30 s again before it reports") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    place(b.r.fake, 1, 500, 10, 3);
    stable_prop(b, 950, 500, 10, 0);  // a bed in another base
    client_steps(b, 181 + 35 * 60);
    REQUIRE(sent_up(b).size() == 1u);
    place(b.r.fake, 1, 0, 10, 0);     // fast travel home: that base streamed out, home not streamed in yet
    remove_entity(b.r.fake, 950);
    client_steps(b, 15 * 60);
    CHECK(sent_up(b).size() == 1u);   // no report of "nothing here" while home streams in
    stable_prop(b, 951, 10, 10, 0);   // home's bed shows up
    client_steps(b, 25 * 60);
    REQUIRE(sent_up(b).size() == 2u);
    CHECK(sent_up(b)[1].find("\"x\":10.0") != std::string::npos);
}

// ---- the 0.6.2 review's smaller findings ----
namespace {
// The seconds of the first "rests M:SS" (or a beast tab's "Rests M:SS") a window shows, or -1.
int rest_shown(const Fake::Win& w) {
    for (const auto& t : w.texts) {
        const size_t at = t.find("ests ");
        if (at == std::string::npos) continue;
        int m = 0, s = 0;
        if (std::sscanf(t.c_str() + at, "ests %d:%d", &m, &s) == 2) return m * 60 + s;
    }
    return -1;
}
// Only the "win" messages of `messages`.
std::vector<std::string> wins(const std::vector<std::string>& messages) {
    std::vector<std::string> out;
    for (const auto& m : messages)
        if (m.find("\"t\":\"win\"") != std::string::npos) out.push_back(m);
    return out;
}
// Player 2 (0xBB) with Grey resting 80 s presses E at the stable: the window's message is in sent_to(b, 2).
void joined_resting_at_stable(BeastRig& b) {
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000bb wolf 80 0 Grey\n"
                  "b 0x00000000000000bb boar 0 0 Tusk\na 0x00000000000000aa Fang\na 0x00000000000000bb Grey\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    at_stable(b);
    Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 2, 960, o.user);
}
// The server sends window `n` to this game, to open it.
void server_opens(BeastRig& b, int n) {
    from_server(b, "{\"t\":\"win\",\"n\":" + std::to_string(n) + ",\"open\":true,\"title\":\"Beasts\",\"rows\":[{\"text\":\"x\"}]}");
}
}  // namespace

TEST_CASE("beastmaster net: once a window was closed on a joined player's game, the server opens another there only within 5 s after a press of E or the stable key") {
    BeastRig b({}, true);
    joined_at_stable(b);
    relay_down(b, 2);
    REQUIRE(b.r.fake.windows.size() == 1u);  // the first opens (beastmaster.as open works for a first look)
    client_click(b, "", EMF_UI_CLOSED);
    take_sent(b, 0);
    for (int n = 7; n < 10; ++n) server_opens(b, n);  // again and again, unasked
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(has_part(sent_up(b), "\"t\":\"closed\"", "\"n\":9"));  // the server hears it is closed
    take_sent(b, 0);
    press_client(b, kE);
    server_opens(b, 10);
    REQUIRE(b.r.fake.windows.size() == 2u);  // asked for: shown
    client_click(b, "", EMF_UI_CLOSED);
    server_opens(b, 11);
    CHECK(b.r.fake.windows.size() == 2u);  // one press, one window
    press_client(b, kE);
    b.r.fake.tick += 6 * 60;
    server_opens(b, 12);
    CHECK(b.r.fake.windows.size() == 2u);  // too late after the press

    BeastRig c({{"stable_key", "R"}}, true);  // another stable key: E (the game's prompt) still counts, and so does R
    joined_at_stable(c);
    relay_down(c, 2);
    client_click(c, "", EMF_UI_CLOSED);
    press_client(c, kE);
    server_opens(c, 7);
    REQUIRE(c.r.fake.windows.size() == 2u);
    client_click(c, "", EMF_UI_CLOSED);
    press_client(c, 'R');
    server_opens(c, 8);
    CHECK(c.r.fake.windows.size() == 3u);
}

TEST_CASE("beastmaster net: a window whose update did not go is closed on the joined player's game") {
    BeastRig b({}, true);
    joined_at_stable(b);
    relay_down(b, 2);
    b.r.fake.net_ok = false;  // the core takes no message for a while
    REQUIRE(b.reply("beastmaster.rename Grey Ash", 2, 0xBB).find("now called Ash") != std::string::npos);
    b.seconds(3);
    take_sent(b, 2);
    b.r.fake.net_ok = true;
    b.seconds(1);
    REQUIRE(has_part(sent_to(b, 2), "\"t\":\"close\"", "\"n\":1"));
    relay_down(b, 2);
    CHECK(b.r.fake.windows_closed == std::vector<std::string>{"beastmaster.stable"});
    b.seconds(3);
    CHECK(sent_to(b, 2).empty());  // closed once
}

TEST_CASE("beastmaster net: a window the joined player's game cannot draw again is closed there and the server hears it") {
    BeastRig b({}, true);
    joined_at_stable(b);
    relay_down(b, 2);
    take_sent(b, 0);
    b.r.fake.window_update_ok = false;
    from_server(b, R"({"t":"win","n":1,"title":"Beasts","rows":[{"text":"x"}]})");
    CHECK(b.r.fake.windows_closed == std::vector<std::string>{"beastmaster.stable"});
    CHECK(has_part(sent_up(b), "\"t\":\"closed\"", "\"n\":1"));
}

TEST_CASE("beastmaster net: a late close of an earlier window leaves the joined player's window open now alone") {
    BeastRig b({}, true);
    joined_at_stable(b);
    relay_down(b, 2);
    const Fake::Win first = b.r.fake.windows.back();
    from_server(b, R"({"t":"close","n":1})");
    press_client(b, kE);
    server_opens(b, 2);
    REQUIRE(b.r.fake.windows.size() == 2u);
    EmfUiEvent e{};  // the core's "closed" for the first window comes only now
    e.size = sizeof e;
    e.kind = EMF_UI_CLOSED;
    e.window = first.id.c_str();
    e.key = "";
    e.from_key = "";
    e.reason = EMF_UI_BY_MOD;
    take_sent(b, 0);
    first.cb(kClient, &e, first.user);
    CHECK_FALSE(has_part(sent_up(b), "\"t\":\"closed\"", "\"n\":2"));
    client_click(b, "beast.Tusk");
    CHECK(has_part(sent_up(b), "\"t\":\"click\"", "\"n\":2"));
}

TEST_CASE("beastmaster net: a joined player's window counts its rests down itself; the server does not send it again for that") {
    BeastRig b({}, true);
    joined_resting_at_stable(b);
    REQUIRE(wins(sent_to(b, 2)).size() == 1u);
    relay_down(b, 2);
    REQUIRE(b.r.fake.windows.size() == 1u);
    const int first = rest_shown(b.r.fake.windows.back());
    REQUIRE(first > 60);
    b.seconds(5);
    CHECK(wins(sent_to(b, 2)).empty());  // the countdown alone sends nothing
    client_steps(b, 181 + 60);           // 300 + 241 ticks since it came: 9 s
    REQUIRE(!b.r.fake.window_updates.empty());
    CHECK(first - rest_shown(b.r.fake.window_updates.back()) == 9);
    b.seconds(11);  // a game that does not count them (Beastmaster 1.15.0) gets them every 15 s
    CHECK(wins(sent_to(b, 2)).size() == 1u);
}

TEST_CASE("beastmaster net: on a resting beast's own tab the joined player's game counts the rest down too") {
    BeastRig b({}, true);
    joined_resting_at_stable(b);
    relay_down(b, 2);
    client_click(b, "beast.Grey");
    relay_up(b, 2, 0xBB);
    REQUIRE(wins(sent_to(b, 2)).size() == 1u);
    relay_down(b, 2);
    const int first = rest_shown(b.r.fake.window_updates.back());
    REQUIRE(first > 60);
    b.seconds(5);
    CHECK(wins(sent_to(b, 2)).empty());
    client_steps(b, 181 + 60);
    CHECK(first - rest_shown(b.r.fake.window_updates.back()) == 9);
}

TEST_CASE("beastmaster net: a countdown with absurd numbers from the server is left as it is") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    from_server(b, R"({"t":"win","n":1,"open":true,"title":"Beasts","rows":[{"text":"Grey rests 99999999999999999999:00"}]})");
    REQUIRE(b.r.fake.windows.size() == 1u);
    client_steps(b, 181 + 120);
    CHECK(b.host->status("beastmaster") == "running");
}

TEST_CASE("beastmaster net: at a stable this game shows, a window the server opens shows without a key press (a controller, another interact key), but not within 3 s of a close") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    stable_prop(b, 950, 0, 10, 40);  // 40 m from this game's player (1, at the origin)
    client_steps(b, 181 + 6 * 60);   // this game has searched
    server_opens(b, 1);              // the free one
    REQUIRE(b.r.fake.windows.size() == 1u);
    client_click(b, "", EMF_UI_CLOSED);
    CHECK_FALSE(b.noted("press E at a stable to open it"));
    server_opens(b, 2);  // far from the stable, no key: not
    server_opens(b, 3);
    CHECK(b.r.fake.windows.size() == 1u);
    size_t notes = 0;
    for (const auto& n : b.r.fake.notes) notes += n.find("press E at a stable to open it") != std::string::npos;
    CHECK(notes == 1u);  // said once
    place(b.r.fake, 950, 0, 10, 3);  // the player walks up to it: 3 m
    client_steps(b, 10 * 60);
    server_opens(b, 4);
    REQUIRE(b.r.fake.windows.size() == 2u);  // at the stable: shown
    client_click(b, "", EMF_UI_CLOSED);
    server_opens(b, 5);  // at once after the close: not
    CHECK(b.r.fake.windows.size() == 2u);
    client_steps(b, 4 * 60);
    server_opens(b, 6);
    CHECK(b.r.fake.windows.size() == 3u);
}

TEST_CASE("beastmaster net: a second press of the wheel key while the server's answer is on its way asks once; the pick from that wheel runs") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    b.spawnable(1);
    press_client(b, VK_F3);                 // a tap ...
    press_client(b, VK_F3, /*keep=*/true);  // ... and at once again, held
    REQUIRE(sent_up(b).size() == 1u);
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE(b.r.fake.wheels.size() == 1u);
    const auto w = b.r.fake.wheels[0];
    const int grey = index_of(w.items, "Call Grey");
    REQUIRE(grey >= 0);
    w.cb(kClient, grey, w.user);
    g_held[VK_F3] = false;
    relay_up(b, 2, 0xBB);
    CHECK(b.r.fake.spawns.size() == 1u);
}

TEST_CASE("beastmaster net: on the host, the first 30 s in which its own game removes no reported stable start when the host is in the world") {
    BeastRig b({}, true);
    flame_altar(b, 900, 0, 0);
    auto step_both = [&](int secs) {
        for (int i = 0; i < secs * 60; ++i) {
            b.host->tick(kClient);
            b.r.fake.tick += 1;
            b.host->tick(kServer);
        }
    };
    remove_entity(b.r.fake, 1);  // the host's player is not in its world yet: its loading screen
    step_both(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));
    REQUIRE(r_lines(b.saved()) == 1u);
    step_both(10);
    add_player(b.r.fake, 1, 0xAA, 0, 10, 0);  // the host is in; its game shows no bed there yet (still streaming in)
    add_entity(b.r.fake, 1);
    step_both(5);
    CHECK(r_lines(b.saved()) == 1u);
    CHECK(listed(b, "seen by a player's game"));
}

TEST_CASE("beastmaster net: messages of a known kind with bad fields write one log line per kind") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    for (int i = 0; i < 5; ++i) {
        from_player(b, 2, 0xBB, R"({"t":"click","n":"one","key":5})");
        from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"i":"x"})");
        from_player(b, 2, 0xBB, R"({"t":"stables","list":7})");
        from_server(b, R"({"t":"line","head":7})");
    }
    CHECK(log_count(b, "bad fields in a click") == 1u);
    CHECK(log_count(b, "bad fields in a pick") == 1u);
    CHECK(log_count(b, "bad fields in a stables") == 1u);
    CHECK(log_count(b, "bad fields in a line") == 1u);
}

TEST_CASE("beastmaster net: a joined player's game does not search for stables while the server's Beastmaster does not answer") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 0;  // no Beastmaster 1.15 on the server
    stable_prop(b, 950, 10, 10, 0);
    client_steps(b, 181);
    const size_t walks = b.r.fake.for_each_calls;
    client_steps(b, 40 * 60);
    CHECK(b.r.fake.for_each_calls == walks);
    b.r.fake.net_peer_version = 1;  // it answers now: the game searches at once
    client_steps(b, 60);
    CHECK(b.r.fake.for_each_calls > walks);
}

TEST_CASE("beastmaster net: a stables report that comes before the world's data is taken once the data is here") {
    BeastRig b({}, true, /*load=*/false);
    b.r.fake.net_peer_version = 1;
    flame_altar(b, 900, 0, 0);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 10, 10, 0));
    fire_load(1);
    b.seconds(35);
    CHECK(listed(b, "seen by a player's game"));
}

// ---- 1.16: beast and stable markers (EMF's markers, lua 1.25) ----
namespace {
const Fake::MarkerCopy* sent_to(const Fake& f, uint32_t player, const std::string& id) {
    const Fake::MarkerCopy* last = nullptr;
    for (const auto& [p, m] : f.markers_sent)
        if (p == player && m.id == id) last = &m;
    return last;
}
bool unsent_to(const Fake& f, uint32_t player, const std::string& id) {
    for (const auto& [p, i] : f.markers_unsent)
        if (p == player && i == id) return true;
    return false;
}
}  // namespace

TEST_CASE("beastmaster 1.16: markers are off by default: a called wolf sends no marker") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(3);
    CHECK(b.r.fake.markers_sent.empty());
}

TEST_CASE("beastmaster 1.16: beast markers on: the owner gets a marker over each beast out, with its name; a dismissed one goes") {
    BeastRig b({{"beast_markers", "1"}});
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    const auto* m = sent_to(b.r.fake, 1, "beastmaster:beast.1234");
    REQUIRE(m != nullptr);
    CHECK(m->text == "Wolf");
    CHECK(m->m.entity == 1234u);
    CHECK(m->m.height == doctest::Approx(1.7f));
    CHECK(m->m.flags ==
          (EMF_MARKER_WORLD | EMF_MARKER_DISTANCE | EMF_MARKER_GAME_MAP | EMF_MARKER_EDGE_ARROW | EMF_MARKER_BAR));
    CHECK(sent_to(b.r.fake, 2, "beastmaster:beast.1234") == nullptr);  // only its owner
    const size_t n = b.r.fake.markers_sent.size();
    b.seconds(3);
    CHECK(b.r.fake.markers_sent.size() == n);  // not sent again while nothing changed
    b.reply("beastmaster.dismiss Wolf");
    b.seconds(2);
    CHECK(unsent_to(b.r.fake, 1, "beastmaster:beast.1234"));
}

// ---- 1.30: tracking: a beast smells out a wild animal to tame ----
namespace {
const char* const kScent = "beastmaster:scent";
}
TEST_CASE("track: with no beast it says to tame one; with none in reach the beast smells nothing; the setting switches it off") {
    BeastRig b;
    CHECK(b.reply("beastmaster.track") == "Tame a beast first: it does the tracking.");
    wolf_out(b);
    b.beast(50, kWolfGraph, 0, 61, kWildBeast, 100, 100);  // loyalty 1 reaches 60 m
    CHECK(b.reply("beastmaster.track") == "Wolf smells nothing you could tame within 60 m.");
    CHECK(b.reply("beastmaster.track").find("needs a moment before it can track again") != std::string::npos);
    BeastRig off({{"track", "0"}});
    wolf_out(off);
    CHECK(off.reply("beastmaster.track").find("Tracking is off") != std::string::npos);
}

TEST_CASE("track: the nearest animal gets a marker for the beast's owner, also with the beast markers off; loyalty reaches farther") {
    BeastRig b;
    wolf_out(b);
    b.reply("beastmaster.loyalty Wolf 3");  // 80 m
    b.beast(50, kWolfGraph, 0, 75, kWildBeast, 100, 100);
    b.beast(51, kWolfGraph, 40, 40, kWildBeast, 100, 100);
    creature(b, 61, 0, 20, kVukahFoe);  // no animal
    CHECK(b.reply("beastmaster.track") == "Wolf has a scent: a wolf, 57 m to the north-east.");
    b.seconds(2);
    const auto* m = sent_to(b.r.fake, 1, kScent);
    REQUIRE(m != nullptr);
    CHECK(m->text == "Wolf");
    CHECK(m->m.entity == 51u);
    CHECK(sent_to(b.r.fake, 2, kScent) == nullptr);
    CHECK(sent_to(b.r.fake, 1, "beastmaster:beast.1234") == nullptr);
}

TEST_CASE("track: a rare snake farther away comes before a nearer wolf; a kind named is the only one looked for") {
    BeastRig b;
    wolf_out(b);
    b.beast(50, kWolfGraph, 0, 20, kWildBeast, 100, 100);
    b.beast(51, kGoldenGraph, 0, -50, kWildBeast, 100, 100);
    component<ecs::ScaleComponent>(b.r.fake, 51).uniformScale = 1.25f;
    CHECK(b.reply("beastmaster.track") == "Wolf has a scent: a golden king snake, 50 m to the south.");
    b.seconds(31);
    CHECK(b.reply("beastmaster.track wolf") == "Wolf has a scent: a wolf, 20 m to the north.");
    b.seconds(31);
    CHECK(b.reply("beastmaster.track panther") == "Wolf smells no panther within 60 m.");
    b.seconds(2);
    CHECK(unsent_to(b.r.fake, 1, kScent));  // the old scent is given up
}

TEST_CASE("track: the marker goes when the player reaches the animal, when it dies, and after 3 minutes with a word") {
    BeastRig b;
    wolf_out(b);
    b.beast(50, kWolfGraph, 0, 40, kWildBeast, 100, 100);
    REQUIRE(b.reply("beastmaster.track").find("has a scent") != std::string::npos);
    b.seconds(2);
    REQUIRE(sent_to(b.r.fake, 1, kScent) != nullptr);
    CHECK_FALSE(unsent_to(b.r.fake, 1, kScent));
    SUBCASE("reached") {
        place(b.r.fake, 50, 0, 10, 9);
        b.seconds(2);
        CHECK(unsent_to(b.r.fake, 1, kScent));
        CHECK_FALSE(b.noted("lost the scent"));
    }
    SUBCASE("dead") {
        b.r.fake.attrs[{50, EMF_ATTR_HEALTH}] = 0;
        b.seconds(2);
        CHECK(unsent_to(b.r.fake, 1, kScent));
    }
    SUBCASE("time") {
        b.seconds(170);
        CHECK_FALSE(unsent_to(b.r.fake, 1, kScent));
        b.seconds(12);
        CHECK(unsent_to(b.r.fake, 1, kScent));
        CHECK(b.noted("Wolf lost the scent."));
    }
}

TEST_CASE("beastmaster 1.19: a beast's marker has a health bar in 5 % steps, sent again when it moves a step") {
    BeastRig b({{"beast_markers", "1"}});
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    const auto* m = sent_to(b.r.fake, 1, "beastmaster:beast.1234");
    REQUIRE(m != nullptr);
    REQUIRE((m->m.flags & EMF_MARKER_BAR) != 0u);
    CHECK(m->m.bar == doctest::Approx(1.0f));
    const int32_t max = b.r.fake.attrs[{1234u, EMF_ATTR_MAX_HEALTH}];
    REQUIRE(max > 0);
    b.r.fake.attrs[{1234u, EMF_ATTR_HEALTH}] = max * 42 / 100;
    b.seconds(1);
    m = sent_to(b.r.fake, 1, "beastmaster:beast.1234");
    REQUIRE(m != nullptr);
    CHECK(m->m.bar < 0.6f);  // 42 % (it may heal a step meanwhile)
    CHECK(m->m.bar >= 0.4f);
    const float steps = m->m.bar / 0.05f;
    CHECK(steps == doctest::Approx(std::round(steps)));
}

TEST_CASE("beastmaster 1.19 (review): on a core older than v47 the beast's marker goes without the bar, and keeps going") {
    BeastRig b({{"beast_markers", "1"}});
    b.r.api.size = static_cast<uint32_t>(offsetof(EmfApi, find_wall_ex));
    b.r.api.version = 46;
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(2);
    const auto* m = sent_to(b.r.fake, 1, "beastmaster:beast.1234");
    REQUIRE(m != nullptr);
    CHECK((m->m.flags & EMF_MARKER_BAR) == 0u);
    CHECK(m->text == "Wolf");
}

// A beast with no position (not placed yet, or out of the world) was sent at (0, 0, 0): a marker at the world's origin.
TEST_CASE("beastmaster: a beast with no position gets no marker; it gets one where it is once it has a place") {
    BeastRig b;
    wolf_out(b);  // markers off (the default)
    b.seconds(1);
    b.r.fake.components.erase({ecs::CurrentTransform::kHash, 1234u});  // no place now
    REQUIRE(b.reply("beastmaster markers on").find("on") != std::string::npos);
    b.host->tick(kServer);  // the same second: the markers' step runs at once, the beasts' check is not due yet
    CHECK(sent_to(b.r.fake, 1, "beastmaster:beast.1234") == nullptr);
    place(b.r.fake, 1234, 3, 10, 1);
    b.seconds(1);
    const auto* m = sent_to(b.r.fake, 1, "beastmaster:beast.1234");
    REQUIRE(m != nullptr);
    CHECK(m->m.x == doctest::Approx(3));
    CHECK(m->m.z == doctest::Approx(1));
}

TEST_CASE("beastmaster 1.16: /beastmaster markers on|off is the player's own choice over the setting") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(1);
    b.reply("beastmaster.call Wolf");
    b.seconds(2);
    CHECK(b.r.fake.markers_sent.empty());
    CHECK(b.reply("beastmaster markers on").find("on") != std::string::npos);
    b.seconds(2);
    CHECK(sent_to(b.r.fake, 1, "beastmaster:beast.1234") != nullptr);
    CHECK(b.reply("beastmaster markers off").find("off") != std::string::npos);
    b.seconds(2);
    CHECK(unsent_to(b.r.fake, 1, "beastmaster:beast.1234"));
    CHECK(b.reply("beastmaster markers maybe").find("on|off") != std::string::npos);
}

TEST_CASE("beastmaster 1.16: stable markers on: the world's stables, square, on the map and in the world within 200 m") {
    BeastRig b({{"stable_markers", "1"}});
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);
    b.seconds(33);
    const Fake::MarkerCopy* m = nullptr;
    for (const auto& [p, c] : b.r.fake.markers_sent)
        if (p == 1 && c.id.rfind("beastmaster:stable.", 0) == 0) m = &c;
    REQUIRE(m != nullptr);
    CHECK(m->m.shape == EMF_MARKER_SQUARE);
    CHECK(m->m.x == doctest::Approx(5));
    CHECK(m->m.max_distance == doctest::Approx(200.0f));
    CHECK((m->m.flags & EMF_MARKER_GAME_MAP) != 0u);
    CHECK(m->text == "Animal bed");
    bool to_guest = false;
    for (const auto& [p, c] : b.r.fake.markers_sent) to_guest |= p == 2 && c.id == m->id;
    CHECK(to_guest);  // the world's stables are everyone's
}

TEST_CASE("beastmaster: beastmaster.spawn puts a wild beast of a species in front of you, to try taming") {
    BeastRig b;
    const std::string r = b.reply("beastmaster.spawn wolf");
    CHECK(r.find("a wild Wolf") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kWolfTemplate);
    const double d = std::sqrt(b.r.fake.spawns[0].x * b.r.fake.spawns[0].x + b.r.fake.spawns[0].z * b.r.fake.spawns[0].z);
    CHECK(d == doctest::Approx(5.0).epsilon(0.05));  // 5 m out (the player stands at the origin)
    CHECK(b.reply("beastmaster.spawn dragon").find("no species dragon") != std::string::npos);
    CHECK(b.r.fake.spawns.size() == 1);
}

TEST_CASE("beastmaster: a beast being tamed stops fighting you, and a tamed one loses its debuffs (a bleed no longer kills it)") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    fighting(b, 50, 1);  // it fights you
    EmfBuff bleed{};
    bleed.size = sizeof bleed;
    bleed.type = 0x777;
    bleed.entity = 900;
    bleed.slot = EMF_BUFF_DEBUFF;
    EmfBuff food{};
    food.size = sizeof food;
    food.type = 0x111;
    food.entity = 901;
    food.slot = EMF_BUFF_FOOD;
    b.r.fake.buffs[50] = {bleed, food};
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    CHECK_FALSE(still_fighting(b, 50));  // calm from the channel's start
    fighting(b, 50, 1);                  // its aggro list still had you
    b.seconds(4);
    CHECK(b.noted("You tamed a wolf: Wolf"));
    CHECK_FALSE(still_fighting(b, 50));  // calm at the tame, and through its protection
    bool bleed_removed = false, food_removed = false;
    for (const auto& a : b.r.fake.buff_asks) {
        bleed_removed |= a.remove && a.target == 50 && a.type == 0x777;
        food_removed |= a.remove && a.target == 50 && a.type == 0x111;
    }
    CHECK(bleed_removed);
    CHECK_FALSE(food_removed);  // only debuffs
}

TEST_CASE("beastmaster: a beast teleported back from far away drops its chase and guards its owner again (it follows)") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    const size_t guards_before = b.guards().size();
    fighting(b, 1234, 777);              // it chased a hare far away
    place(b.r.fake, 1234, 130, 10, 0);   // too far at once: it is brought back
    b.seconds(1);
    REQUIRE(teleports_of(b.r.fake, 1234) >= 1);
    CHECK_FALSE(still_fighting(b, 1234));  // the chase is dropped
    const auto g = b.guards();
    REQUIRE(g.size() > guards_before);
    CHECK(g.back() == std::make_pair(1234u, 1u));  // guarding its owner again
    fighting(b, 1234, 777);              // the game still had the hare
    b.seconds(2);
    CHECK_FALSE(still_fighting(b, 1234));  // kept calm for a moment after the move
}

// Seen live (enemy01 state read every second): a tamed wolf, calmed, stayed in Combat (6) with no target and no aggro
// and stood 15 m from its owner; set to Idle (2) it came to them at once.
TEST_CASE("beastmaster: a calmed beast left in the game's Combat state goes back to Idle (so it follows); one that follows is left alone") {
    using S = emf::gen::enemy01::State;
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    fighting(b, 50, 1);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 50).state = S::Combat;
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    REQUIRE(b.noted("You tamed a wolf: Wolf"));
    CHECK(now_of<ecs::DynamicEnemy01BehaviorState>(b, 50).state == S::Idle);
    live_of<ecs::DynamicEnemy01BehaviorState>(b, 50).state = S::Guard;  // it follows its owner
    b.seconds(1);  // still in its protection: calmed every step
    CHECK(now_of<ecs::DynamicEnemy01BehaviorState>(b, 50).state == S::Guard);

    BeastRig chase;  // brought back from a far chase, in Combat
    wolf_out(chase);
    chase.seconds(1);
    fighting(chase, 1234, 777);
    component<ecs::DynamicEnemy01BehaviorState>(chase.r.fake, 1234).state = S::Combat;
    place(chase.r.fake, 1234, 130, 10, 0);
    chase.seconds(1);
    REQUIRE(teleports_of(chase.r.fake, 1234) >= 1);
    CHECK(now_of<ecs::DynamicEnemy01BehaviorState>(chase, 1234).state == S::Idle);
}

// Seen live: a wild wolf bit a just-tamed wolf through its protection, which kept it from fighting anything; it fell
// 8 s after the tame.
TEST_CASE("beastmaster: through its protection a tamed beast stops fighting players only; it may fight a monster") {
    using S = emf::gen::enemy01::State;
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::Health>(b.r.fake, 50);  // its protection holds the game's Health minimum
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    REQUIRE(b.noted("You tamed a wolf: Wolf"));
    creature(b, 70, 0, 8, kWildBeast);  // a wild wolf bites it
    fighting(b, 50, 70);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 50).state = S::Combat;
    b.seconds(1);  // still in its protection
    CHECK(still_fighting(b, 50));
    CHECK(now_of<ecs::DynamicEnemy01BehaviorState>(b, 50).state == S::Combat);
    fighting(b, 50, 1);  // the game still had its tamer
    b.seconds(1);
    CHECK_FALSE(still_fighting(b, 50));
    CHECK(now_of<ecs::DynamicEnemy01BehaviorState>(b, 50).state == S::Idle);
}

// ---- training (1.21): beasts sent to a Training Grounds (the beasts pack's) earn loyalty by the game's clock ----
namespace {
constexpr const char* kTrainingModel = "bb3549a0-5088-4c3b-8057-3a7e48a59ad6";
// A Training Grounds `id` at (x, 10, z) in the base of the flame altar 900 at (0, 0): found by the next search.
void training_grounds(BeastRig& b, uint32_t id, double x, double z) {
    flame_altar(b, 900, 0, 0);
    stable_prop(b, id, x, 10, z, kTrainingModel);
}
}  // namespace

TEST_CASE("training: a beast goes to the nearest Training Grounds with room; one more than its room is refused; untrain brings it back") {
    BeastRig b;
    three_beasts(b);
    CHECK(says(b.reply("beastmaster.train Fang"), "No Training Grounds in this world yet"));
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    CHECK(says(b.reply("beastmaster.train Fang"), "Fang goes to the Training Grounds"));
    CHECK(says(b.reply("beastmaster.train Fang"), "training already"));
    CHECK(says(b.reply("beastmaster.train Tusk"), "Tusk goes to the Training Grounds"));
    CHECK(says(b.reply("beastmaster.train Rex"), "full (2 of 2)"));  // training_room: 2
    CHECK(says(b.reply("beastmaster.train"), "Fang trains at the Training Grounds at 10, 10, 0 (loyalty 1, 0 % of a point)"));
    CHECK(says(b.reply("beastmaster.untrain Fang"), "Fang is back in the stable"));
    CHECK(says(b.reply("beastmaster.untrain Fang"), "Fang is not training"));
    CHECK(says(b.reply("beastmaster.train Rex"), "Rex goes to the Training Grounds"));
    CHECK(says(b.saved(), "g 0x00000000000000aa 0.0000 10.0,10.0,0.0 Rex"));
    CHECK(says(b.saved(), "q 10.0 10.0 0.0 "));
    CHECK_FALSE(says(b.saved(), "10.0,10.0,0.0 Fang"));  // brought back: no g line
}

TEST_CASE("training: a beast that is out is not sent; calling a beast in training ends its training") {
    BeastRig b;
    three_beasts(b);
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));
    b.spawnable(1);
    REQUIRE(says(b.reply("beastmaster.call Fang"), "comes"));
    CHECK(says(b.reply("beastmaster.train"), "None of your beasts is training"));
    CHECK(says(b.reply("beastmaster.train Fang"), "Fang is out: dismiss it first"));
}

TEST_CASE("training: 3 loyalty points a game day by the game's clock while its owner is in the world; a night slept through counts, a jump over 12 h not") {
    BeastRig b;
    three_beasts(b);
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    set_daytime(b.r.fake, 6.0);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));
    b.seconds(2);
    set_daytime(b.r.fake, 14.0);  // 8 game hours: one point
    b.seconds(2);
    CHECK(says(b.saved(), "y 0x00000000000000aa 1 Fang"));
    set_daytime(b.r.fake, 13.0);  // round the clock (23 h): a clock set, nothing counts
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.train"), "Fang trains at the Training Grounds at 10, 10, 0 (loyalty 1, 0 % of a point)"));
    set_daytime(b.r.fake, 22.0);  // 9 game hours, then a night slept through (22 to 6: 8 h): one and a half points more
    b.seconds(2);
    set_daytime(b.r.fake, 6.0);
    b.seconds(2);
    CHECK(says(b.saved(), "y 0x00000000000000aa 3 Fang"));
    CHECK(says(b.reply("beastmaster.train"), "(loyalty 1, 12 % of a point)"));  // 17 h: 2.125 points
    // its owner leaves the world: nothing counts
    b.r.fake.components.erase({ecs::PlayerState::kHash, 1});
    b.seconds(2);
    set_daytime(b.r.fake, 14.0);
    b.seconds(2);
    CHECK(says(b.saved(), "y 0x00000000000000aa 3 Fang"));
    // 0 a day: training only looks
    component<ecs::PlayerState>(b.r.fake, 1);
    b.r.fake.settings["beastmaster.training_points"] = "0";
    b.seconds(2);
    set_daytime(b.r.fake, 22.0);
    b.seconds(2);
    CHECK(says(b.saved(), "y 0x00000000000000aa 3 Fang"));
}

TEST_CASE("training: a save's g and q lines load back: a beast trains on at a Training Grounds nobody is near") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\ng 0x00000000000000aa 0.5000 300.0,10.0,0.0 Fang\n"
                  "q 300.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(says(b.reply("beastmaster.train"), "Fang trains at the Training Grounds at 300, 10, 0 (loyalty 1, 50 % of a point)"));
    set_daytime(b.r.fake, 6.0);
    b.seconds(2);
    set_daytime(b.r.fake, 10.0);  // 4 game hours: half a point, the first whole one
    b.seconds(2);
    CHECK(says(b.saved(), "y 0x00000000000000aa 1 Fang"));
    CHECK(says(b.saved(), "q 300.0 10.0 0.0 -"));  // still known: nobody near it saw it gone
}

TEST_CASE("training: a Training Grounds a player near it no longer sees for 30 s is gone: its beasts go back to the stable") {
    BeastRig b;
    three_beasts(b);
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));
    remove_entity(b.r.fake, 960);  // taken down, the player 10 m from it
    b.seconds(65);                 // the next search (every 30 s), then 30 s unseen
    CHECK(says(b.reply("beastmaster.train"), "None of your beasts is training"));
    CHECK_FALSE(says(b.saved(), "q 10.0 10.0 0.0"));
    bool heard = false;
    for (const auto& n : b.r.fake.notes) heard = heard || n.find("Fang's Training Grounds is gone") != std::string::npos;
    for (const auto& [p, t] : b.r.fake.tells) heard = heard || t.find("Fang's Training Grounds is gone") != std::string::npos;
    CHECK(heard);
}

TEST_CASE("training: a friend who fast travels to a Training Grounds does not end it before their game has told of it") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\ng 0x00000000000000aa 0.5000 300.0,10.0,0.0 Fang\n"
                  "q 300.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    flame_altar(b, 900, 290, 0);
    b.seconds(60);
    place(b.r.fake, 2, 305, 10, 0);
    b.seconds(38);  // their game tells what it shows 30 s after a fast travel, at its next search (every 5 s)
    CHECK(says(b.reply("beastmaster.train"), "Fang trains at the Training Grounds at 300, 10, 0"));
    from_player(b, 2, 0xBB, report_of(kTrainingModel, 300, 10, 0));
    b.seconds(120);
    CHECK(says(b.reply("beastmaster.train"), "Fang trains at the Training Grounds at 300, 10, 0"));
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[]})");  // taken down: it ends still
    b.seconds(65);
    CHECK(says(b.reply("beastmaster.train"), "None of your beasts is training"));
}

TEST_CASE("home: a beast in training does not show up in the Large Stable; it shows up at its Training Grounds") {
    BeastRig b;
    three_beasts(b);
    large_stable(b, 950, 10, 0);
    training_grounds(b, 960, -10, 0);
    homes_ready(b, 4);
    b.seconds(32);
    REQUIRE(b.r.fake.spawns.size() == 3);
    REQUIRE(says(b.reply("beastmaster.train Rex"), "goes to the Training Grounds"));
    b.seconds(2);
    CHECK(destroyed(b, 1236));  // Rex left the Large Stable
    b.seconds(5);
    REQUIRE(b.r.fake.spawns.size() >= 4);  // shown once more: on the Training Grounds (then maybe the dummy's target)
    CHECK(spawned_as(b.r.fake.spawns[3], kHomeHound));
    CHECK(std::hypot(b.r.fake.spawns[3].x + 10, b.r.fake.spawns[3].z) < 1.6);
}

namespace {
constexpr const char* kDummyTarget = "217bfc46-d4c4-4732-b097-0e8564cb57bc";  // Base_Door_Collision
// Player 1's Fang and Tusk in training at a Training Grounds at (10, 10, 0): shown as 1234 and 1235 (1236 is ready for
// the dummy's target).
void two_training(BeastRig& b) {
    three_beasts(b);
    training_grounds(b, 960, 10, 0);
    homes_ready(b, 3);
    b.seconds(32);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));
    REQUIRE(says(b.reply("beastmaster.train Tusk"), "goes to the Training Grounds"));
    b.seconds(2);
}
}  // namespace

TEST_CASE("training: the beasts in training show up on their Training Grounds, on spots round the dummy, as player-side creatures") {
    BeastRig b;
    two_training(b);
    REQUIRE(b.r.fake.spawns.size() == 2);
    for (uint32_t i = 0; i < 2; ++i) {
        const auto& s = b.r.fake.spawns[i];
        const double r = std::hypot(s.x - 10, s.z - 0);
        CHECK(r > 1.0);
        CHECK(r < 1.6);
        CHECK(s.y > 10.3);
        CHECK(b.faction(1234 + i) == kPlayerAlly);
    }
    CHECK(says(b.reply("beastmaster.home"), "None of your beasts is in a Large Stable"));
}

TEST_CASE("training: the first scene is an attack: an enemy order (allies) on the dummy's invisible target, renewed every 3 s") {
    RollRig b;
    b.roll(0.99);  // the longest times: the first scene 12 s after showing up, a 15 s attack
    two_training(b);
    b.seconds(13);  // the first scene's start
    REQUIRE(b.r.fake.spawns.size() == 3);
    CHECK(spawned_as(b.r.fake.spawns[2], kDummyTarget));
    CHECK(std::hypot(b.r.fake.spawns[2].x - 10, b.r.fake.spawns[2].z) < 0.01);  // at the dummy
    for (uint32_t id : {1234u, 1235u}) {
        CAPTURE(id);
        const auto o = orders_of(b, id);
        REQUIRE_FALSE(o.empty());
        CHECK(o.back().target == 1236);
        CHECK((o.back().flags & EMF_ORDER_ALLIES) != 0);
        CHECK(o.back().seconds == doctest::Approx(4.0));
    }
    const size_t before = orders_of(b, 1234).size();
    b.seconds(4);
    CHECK(orders_of(b, 1234).size() > before);  // renewed while the attack lasts
    CHECK(b.r.fake.spawns.size() == 3);         // one target for the Training Grounds
}

TEST_CASE("training: an attack is followed by another scene, then attacks again; the dummy's target goes when no beast of it is shown") {
    RollRig b;
    b.roll(0.0);  // the shortest times, and the first scene in the list: 5 s, an 8 s attack, a 10 s rest, an attack
    two_training(b);
    b.seconds(5);
    REQUIRE_FALSE(orders_of(b, 1234).empty());  // the attack began
    b.seconds(10);                              // it ended (8 s): a rest
    const size_t n = orders_of(b, 1234).size();
    b.seconds(4);
    CHECK(orders_of(b, 1234).size() == n);  // no orders while it rests
    b.seconds(6);
    CHECK(orders_of(b, 1234).size() > n);   // attacking again
    REQUIRE(says(b.reply("beastmaster.untrain Fang"), "back in the stable"));
    REQUIRE(says(b.reply("beastmaster.untrain Tusk"), "back in the stable"));
    b.seconds(2);
    CHECK(destroyed(b, 1234));
    CHECK(destroyed(b, 1235));
    CHECK(destroyed(b, 1236));  // the target too
}

TEST_CASE("training: a beast is shown only at its own Training Grounds, and only while its owner is within 50 m of it") {
    BeastRig b;
    three_beasts(b);
    training_grounds(b, 960, 10, 0);
    stable_prop(b, 961, -10, 10, 0, kTrainingModel);
    homes_ready(b, 3);
    b.seconds(32);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));  // the nearest: both 10 m away
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 1);
    const double gx = b.r.fake.spawns[0].x > 0 ? 10 : -10;
    CHECK(says(b.reply("beastmaster.train"), gx > 0 ? "at 10, 10, 0" : "at -10, 10, 0"));
    place(b.r.fake, 1, 0, 10, -100);  // the owner goes 100 m away: it leaves the platform (and trains on)
    b.seconds(2);
    CHECK(destroyed(b, 1234));
}

TEST_CASE("training: the Beasts window sends the selected beast to training and brings it back; no such button without a Training Grounds") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    click(b, "beast.Tusk");
    CHECK(row_at(shown(b), "train") == -1);  // no Training Grounds in the world
    CHECK(row_at(shown(b), "untrain") == -1);
    training_grounds(b, 970, 10, 0);
    b.seconds(32);
    click(b, "beast.Tusk");
    REQUIRE(row_at(shown(b), "train") != -1);
    CHECK(text_at(shown(b), "train") == "Train");
    CHECK((flags_at(shown(b), "train") & EMF_UI_DISABLED) == 0u);
    click(b, "train");
    CHECK(shows(shown(b), "Tusk goes to the Training Grounds"));
    CHECK(text_at(shown(b), "untrain") == "End training");
    const std::string called = b.reply("beastmaster.call Tusk");
    CHECK_MESSAGE(called.find("Tusk is training: make it active at a stable") != std::string::npos, called);
    click(b, "tab.stable");
    CHECK(text_at(shown(b), "beast.Tusk") == "Tusk (boar, loyalty 1, training)");
    click(b, "beast.Tusk");
    click(b, "untrain");
    CHECK(shows(shown(b), "Tusk is back in the stable"));
    CHECK(text_at(shown(b), "train") == "Train");
}

// Review (2026-11-23): a Training Grounds' place comes rounded differently from a joined player's report than from the
// host's world; it is the same Training Grounds within 1 m.
TEST_CASE("training: a Training Grounds found a few centimetres from a known one is that one: its beasts show and keep training") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\na 0x00000000000000aa Fang\ng 0x00000000000000aa 0.0000 10.0,10.0,0.0 Fang\n"
                  "q 10.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 960, 10.06, 10, 0, kTrainingModel);  // "10.1,10.0,0.0" by its own place
    homes_ready(b, 2);
    b.seconds(70);  // found, and long past the 30 s a missing one is given
    CHECK(says(b.reply("beastmaster.train"), "Fang trains at the Training Grounds at 10, 10, 0"));
    REQUIRE_FALSE(b.r.fake.spawns.empty());  // shown on it
    CHECK(std::hypot(b.r.fake.spawns[0].x - 10, b.r.fake.spawns[0].z) < 1.6);
    CHECK_FALSE(says(b.saved(), "q 10.1"));  // no second Training Grounds
}

TEST_CASE("training: a beast goes only to a Training Grounds within 50 m of its owner, and the reply names it") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "b 0x00000000000000aa hound 0 0 Rex\na 0x00000000000000aa Fang\ns 1\n"
                  "q 300.0 10.0 0.0 -\n");  // a Training Grounds in another base, known from before
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    CHECK(says(b.reply("beastmaster.train Fang"), "Fang goes to the Training Grounds at 10, 10, 0"));
    CHECK(says(b.reply("beastmaster.train Tusk"), "Tusk goes to the Training Grounds at 10, 10, 0"));
    CHECK(says(b.reply("beastmaster.train Rex"), "full (2 of 2)"));  // not sent to one far away
    place(b.r.fake, 1, 0, 10, -100);
    CHECK(says(b.reply("beastmaster.untrain Fang"), "back in the stable"));
    CHECK(says(b.reply("beastmaster.train Fang"), "No Training Grounds within 50 m of you"));
}

TEST_CASE("training: a clock set back (or forward more than 12 h) counts nothing; a renamed beast trains on") {
    BeastRig b;
    three_beasts(b);
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    set_daytime(b.r.fake, 12.0);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));
    b.seconds(2);
    set_daytime(b.r.fake, 11.0);  // set back an hour: not 23 game hours of training
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.train"), "(loyalty 1, 0 % of a point)"));
    REQUIRE(says(b.reply("beastmaster.rename Fang Grey Fang"), "is now called Grey Fang"));
    CHECK(says(b.saved(), "g 0x00000000000000aa 0.0000 10.0,10.0,0.0 Grey Fang"));
    set_daytime(b.r.fake, 19.0);  // 8 game hours: a point
    b.seconds(2);
    CHECK(says(b.saved(), "y 0x00000000000000aa 1 Grey Fang"));
}

// ---- critters (1.21, GitHub #47): beasts leave small critters (rats) alone, unless one attacks ----
namespace {
constexpr const char* kRatGraph = "57a2f080-1f1e-4d18-8170-2d80b756fe56";  // Enemy_Wildbeast_Rat_hook's
}  // namespace

// A player's idea: their wolf killed every rat in an old house; they liked the rats running around.
TEST_CASE("critters: an aggressive beast leaves a rat alone; a rat that bites its owner is hunted; 30 s later the hunt ends") {
    BeastRig b;
    wolf_out(b);
    b.beast(72, kRatGraph, 5, 20, kWildBeast, 30, 30);
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    b.seconds(3);
    CHECK(ordered(b, 1234) == 0u);
    deliver(b.r.fake, "HitEvent", hit_event(72, 1));  // it bites the player
    b.seconds(3);
    CHECK(ordered(b, 1234) == 72u);
    b.seconds(29);  // 30 s after the bite it is spared again: the hunt ends and no new one picks it
    CHECK(ordered(b, 1234) == 0u);
}

TEST_CASE("critters: Attack on a rat is the player's call: the order holds and its fight is not cleared") {
    BeastRig b;
    wolf_out(b);
    b.beast(72, kRatGraph, 0, 10, kWildBeast, 30, 30);
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);  // right at the rat
    CHECK(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    fighting(b, 1234, 72);
    b.seconds(2);
    CHECK(ordered(b, 1234) == 72u);
    CHECK(still_fighting(b, 1234));
}

TEST_CASE("critters: a beast's own fight against a rat is cleared every step; one that bit it is fought for 30 s; with the setting off a rat is a foe") {
    BeastRig b;
    wolf_out(b);
    b.beast(72, kRatGraph, 0, 3, kWildBeast, 30, 30);
    fighting(b, 1234, 72);  // its own senses picked the rat
    b.seconds(1);
    CHECK_FALSE(still_fighting(b, 1234));
    deliver(b.r.fake, "HitEvent", hit_event(72, 1234));  // the rat bites the beast
    fighting(b, 1234, 72);
    b.seconds(1);
    CHECK(still_fighting(b, 1234));
    b.seconds(31);  // 30 s after the bite it is a critter again
    fighting(b, 1234, 72);
    b.seconds(1);
    CHECK_FALSE(still_fighting(b, 1234));
    b.r.fake.settings["beastmaster.spare_critters"] = "false";
    fighting(b, 1234, 72);
    b.seconds(1);
    CHECK(still_fighting(b, 1234));
}

// ---- our animals in the wild (replace.lua, the wilds pack) ----
namespace {
constexpr const char* kSabreGraph = "9c1b120e-4901-495c-9cc0-5de134fbe140";
constexpr const char* kGoatGraph = "1fc6e01e-f25b-4aeb-a5a0-2d3fb2c727f5";
constexpr const char* kFoxTemplate = "2e377d42-ff1e-4e6e-b77a-1596e9404afd";          // wilds_fox
constexpr const char* kArcticFoxTemplate = "9c54a6f2-8075-4688-8668-533b44fddd8c";    // wilds_fox_arctic
constexpr const char* kBlackBearTemplate = "797eac81-cf61-413b-8ae4-81297aac0ae6";    // wilds_bear_black
constexpr const char* kSnowBearTemplate = "8027e2cc-db55-4242-9977-a0dcf5fabbb6";     // wilds_bear_snow
constexpr const char* kWildsGoatTemplate = "2d1e9269-b64b-44b5-94c5-7543f5be2ae6";    // wilds_goat
constexpr const char* kSnowSabretoothModel = "3d555869-f7ef-4462-b341-06cad1b2d7e6";  // the game's render model
constexpr int kWildlife = 5, kScavenger = 4;

// A rig past the first walk of the world (what it found stays the game's), with the next spawn ready. The players have
// the game's Faction (7, Player) as in game.
RollRig& walked(RollRig& b) {
    for (uint32_t p : {1u, 2u}) component<ecs::Faction>(b.r.fake, p).faction = static_cast<emf::gen::FactionType>(7);
    b.seconds(11);
    b.spawnable(2);
    return b;
}
// Player 3 (account 0xCC) joins at (x, 10, z), with the game's Faction.
void join_player(RollRig& b, double x, double z) {
    add_player(b.r.fake, 3, 0xCC, x, 10, z);
    component<ecs::Faction>(b.r.fake, 3).faction = static_cast<emf::gen::FactionType>(7);
    add_entity(b.r.fake, 3);
}
// A game wolf (no ScaleComponent) at level 17 that turns up at (x, 10, z), facing +x.
void game_wolf(RollRig& b, uint32_t id, double x, double z) {
    b.beast(id, kWolfGraph, x, z, kWildBeast, 100, 100);
    component<ecs::Level>(b.r.fake, id).dataStorage[0] = 17;
    auto& t = live_of<ecs::CurrentTransform>(b, id);
    t.transform.orientation.y = 0.70710678f;  // a quarter turn about the up axis: facing +x (yaw 90)
    t.transform.orientation.w = 0.70710678f;
}
bool swapped(RollRig& b, uint32_t id) { return contains(b.r.fake.destroyed, id); }
}  // namespace

TEST_CASE("wilds swap: a game wolf that turns up 40 m away is now and then a fox in its place: its level, facing its way") {
    RollRig b;
    walked(b);
    b.roll(0.10);  // over the 4 % of the colours, under 4 + 15: one of the wolf's animals (the fox)
    game_wolf(b, 50, 0, -40);
    b.seconds(12);  // the next walk finds it; no client world answers for its model within a second: the plain wolf
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kFoxTemplate);
    CHECK(std::abs(b.r.fake.spawns[0].x - 0.0) + std::abs(b.r.fake.spawns[0].z + 40.0) < 0.01);
    CHECK(b.r.fake.spawns[0].facing);
    CHECK(std::abs(b.r.fake.spawns[0].yaw - 90.0f) < 0.5f);
    CHECK(swapped(b, 50));
    CHECK(now_of<ecs::Level>(b, 1234).dataStorage[0] == 17);
    b.seconds(30);
    CHECK(b.r.fake.spawns.size() == 1);  // once
}

TEST_CASE("wilds swap: a creature rolled once stays the game's for good; settings at 0 swap nothing") {
    RollRig b;
    walked(b);
    b.roll(0.5);
    game_wolf(b, 50, 0, -40);
    b.seconds(12);
    b.roll(0.01);
    b.seconds(30);
    CHECK(b.r.fake.spawns.empty());
    CHECK(!swapped(b, 50));

    RollRig off({{"wild_replace_pct", "0"}, {"wild_coat_pct", "0"}});
    walked(off);
    off.roll(0.0);
    game_wolf(off, 50, 0, -40);
    off.seconds(30);
    CHECK(off.r.fake.spawns.empty());
    CHECK(!swapped(off, 50));
}

TEST_CASE("wilds swap: a colour version now and then (4 %): stronger by wild_coat_strength (125 %), health and damage") {
    RollRig b;
    walked(b);
    b.roll(0.01);
    game_wolf(b, 50, 0, -40);
    auto& dm = component<ecs::DamageMod>(b.r.fake, 1234);
    dm.dataStorage[2] = 2.0f;
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.715f;  // its template's size
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kArcticFoxTemplate);
    auto& h = component<ecs::Health>(b.r.fake, 1234);
    h.dataStorage[2] = 40;
    b.seconds(2);
    CHECK(h.dataStorage[3] == 10);  // 40 + 10 = 1.25 x 40
    CHECK(std::abs(dm.dataStorage[2] - 2.5f) < 0.001f);
    b.seconds(5);
    CHECK(std::abs(dm.dataStorage[2] - 2.5f) < 0.001f);  // once
    dm.dataStorage[2] = 2.2f;  // the game's rescale to a level writes its own value: the bonus goes on top again
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).lastDamageMultiplier = 2.2f;
    b.seconds(1);
    CHECK(std::abs(dm.dataStorage[2] - 2.75f) < 0.001f);
}

TEST_CASE("wilds swap: what the game adds to a colour version's damage and takes off again leaves nothing behind") {
    RollRig b;
    walked(b);
    b.roll(0.01);
    game_wolf(b, 50, 0, -40);
    component<ecs::DamageMod>(b.r.fake, 1234).dataStorage[2] = 2.0f;
    b.seconds(12);
    REQUIRE(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.5));
    place(b.r.fake, 1234, 0, 10, -40);  // it is in the world's lists
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.715f;
    add_entity(b.r.fake, 1234);
    for (int i = 0; i < 50; ++i) {
        live_of<ecs::DamageMod>(b, 1234).dataStorage[2] += 0.5f;
        b.seconds(2);
        live_of<ecs::DamageMod>(b, 1234).dataStorage[2] -= 0.5f;
        b.seconds(2);
    }
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.5));
}

TEST_CASE("wilds swap: a colour version tamed is stronger by its role numbers, not by its wild bonus too") {
    RollRig b;
    walked(b);
    b.roll(0.01);
    game_wolf(b, 50, 0, -40);
    component<ecs::DamageMod>(b.r.fake, 1234).dataStorage[2] = 2.0f;
    b.seconds(12);
    REQUIRE(guid_text(b.r.fake.spawns.at(0).guid) == kArcticFoxTemplate);
    REQUIRE(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.5));
    b.beast(1234, kWolfGraph, 0, 5, kWildBeast, 20, 100);  // beaten down in front of player 1
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.715f;
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    REQUIRE(b.reply("beastmaster.list").find("1. Arctic fox - arctic fox") != std::string::npos);
    // its template's 2.0, times its role 1.35 and Beast damage 125 %
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.0 * 1.35 * 1.25));
}

TEST_CASE("wilds alpha: one in ten of our animals comes 1.2 times as big, 1.5 times as tough, and is told of once") {
    RollRig b;
    walked(b);
    b.roll(0.045);  // over the 4 % of the colours by less than a tenth of the 15 %: a fox, an alpha
    game_wolf(b, 50, 0, -40);
    component<ecs::DamageMod>(b.r.fake, 1234).dataStorage[2] = 2.0f;
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.78f;
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kFoxTemplate);
    CHECK(scale_given(b.r.fake.spawns[0]) == doctest::Approx(0.65 * 1.2));
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(3.0));
    place(b.r.fake, 1234, 0, 10, -40);
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    add_entity(b.r.fake, 1234);
    b.seconds(12);
    CHECK(b.noted("An alpha fox is near, 40 m to the south"));

    RollRig plain;  // the rest of the roll: a fox at its own size
    walked(plain);
    plain.roll(0.10);
    game_wolf(plain, 50, 0, -40);
    plain.seconds(12);
    REQUIRE(plain.r.fake.spawns.size() == 1);
    CHECK(scale_given(plain.r.fake.spawns[0]) == -1.0f);

    RollRig off({{"wild_alpha_pct", "0"}});
    walked(off);
    off.roll(0.045);
    game_wolf(off, 50, 0, -40);
    off.seconds(12);
    REQUIRE(off.r.fake.spawns.size() == 1);
    CHECK(scale_given(off.r.fake.spawns[0]) == -1.0f);
}

TEST_CASE("legend: a wild wolf can turn out to be Stormcrest: told of once, only one in the world, won over with food alone") {
    RollRig b({{"wild_legend_pct", "100"}, {"natures", "1"}});
    b.r.fake.item_names[0x501] = "Food_T1_raw_bad_meat_LeanMeat";
    walked(b);
    b.roll(0.10);
    game_wolf(b, 50, 0, -40);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.23f;
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == "1fd9169d-3877-4526-9144-9a0e97260dbc");
    CHECK(scale_given(b.r.fake.spawns[0]) == -1.0f);  // its template's size: never an alpha on top
    b.beast(1234, kWolfGraph, 0, -40, kWildBeast, 100, 100);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.23f;
    b.seconds(12);
    CHECK(b.noted("Stormcrest is near, 40 m to the south: a legendary wolf. Only food wins it over (Lean Meat)."));
    game_wolf(b, 51, 0, -45);  // a second wolf while it lives: one of the others
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(guid_text(b.r.fake.spawns[1].guid) == kFoxTemplate);
    b.beast(1234, kWolfGraph, 0, 5, kWildBeast, 10, 100);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.23f;
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame") == "Stormcrest is a legend: only food wins it over. Choose Feed with Lean Meat in your bag (6 times).");
    CHECK(b.reply("beastmaster.feed") == "You offer Stormcrest some Lean Meat.");
    CHECK(b.reply("beastmaster.inspect").find("Stormcrest: a legendary wolf. Only food wins it over: Feed it Lean Meat (6 times).") == 0);
}

TEST_CASE("wilds: an animal of ours asked for before the game has placed it stays known; one that never comes is let go") {
    RollRig b;
    b.edit_main("-- the scent a beast has of a wild animal\n",
                "emf.command(\"ours\", \"test\", function(w, a)\n"
                "  if a[2] then replace:adopt(tonumber(a[1]), species.by_id(a[2])) end\n"
                "  emf.reply((replace:species_of(w, tonumber(a[1])) or { id = \"unknown\" }).id)\n"
                "end)\n");
    walked(b);
    CHECK(b.reply("beastmaster.ours 7001 fox") == "fox");  // no position and no size yet
    b.beast(7001, kWolfGraph, 0, 30, kWildBeast, 100, 100);
    CHECK(b.reply("beastmaster.ours 7001") == "fox");  // placed, its size not there yet
    component<ecs::ScaleComponent>(b.r.fake, 7001).uniformScale = 0.65f;
    CHECK(b.reply("beastmaster.ours 7001") == "fox");
    b.seconds(25);
    CHECK(b.reply("beastmaster.ours 7001") == "fox");
    component<ecs::ScaleComponent>(b.r.fake, 7001).uniformScale = 1.0f;  // the id is another creature's now
    CHECK(b.reply("beastmaster.ours 7001") == "unknown");
    CHECK(b.reply("beastmaster.ours 7002 fox") == "fox");
    b.seconds(5);
    CHECK(b.reply("beastmaster.ours 7002") == "unknown");
}

TEST_CASE("legend: six baits, up to 20 s apart in all, win one over; what it says then") {
    RollRig b({{"natures", "0"}});
    b.r.fake.item_names[0x501] = "Food_T1_raw_bad_meat_LeanMeat";
    walked(b);
    const std::string said = b.reply("beastmaster.spawn stormcrest");
    CAPTURE(said);
    CHECK(said.find("in front of you: only food wins it over (beastmaster.feed, 6 times)") != std::string::npos);
    b.beast(1234, kWolfGraph, 0, 5, kWildBeast, 100, 100);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.23f;
    b.look(1, 0, 10.5, 0, 0);
    for (int i = 0; i < 6; ++i) {
        b.reply("beastmaster.feed");
        REQUIRE(b.r.fake.takes.size() == static_cast<size_t>(i + 1));
        const EmfItemsRequest t = b.r.fake.takes.back();
        t.cb(kServer, t.entity, t.item, t.count, 1, t.user);
        b.seconds(3);
    }
    CHECK(b.faction(1234) == kPlayerAlly);
    CHECK(b.noted("You won over Stormcrest, a legendary wolf. New in your journal: 1 of "));
}

TEST_CASE("legend: a wilds pack without the legends: the ordinary animal comes, and the others keep coming") {
    RollRig b({{"wild_legend_pct", "100"}});
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "local spawn = emf.spawn\n"
                "emf.spawn = function(w, t, ...) if t == \"1fd9169d-3877-4526-9144-9a0e97260dbc\" then return 0 end return spawn(w, t, ...) end\n");
    walked(b);
    b.roll(0.10);
    game_wolf(b, 50, 0, -40);
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kFoxTemplate);
    game_wolf(b, 51, 0, -45);
    b.seconds(12);
    CHECK(b.r.fake.spawns.size() == 2);
}

TEST_CASE("legend: wild_swap's plain roll gives an ordinary animal; a beast tracks a legend before any coat") {
    RollRig b;
    walked(b);
    game_wolf(b, 50, 0, -40);
    b.reply("beastmaster.wild_swap 50");
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) != "1fd9169d-3877-4526-9144-9a0e97260dbc");
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"rank\", \"test\", function(w, a) emf.reply(tostring(require(\"track\").rank(species.by_id(a[1])))) end)\n");
    CHECK(b.reply("beastmaster.rank white_wolf") == "3");
    CHECK(b.reply("beastmaster.rank stormcrest") == "4");
}

TEST_CASE("journal: an added kind whose family names an unknown one is a family of its own, not an error") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "species.list[#species.list + 1] = { id = \"odd\", name = \"Odd one\", family = \"nobody\" }\n");
    CHECK(b.reply("beastmaster.journal").find("Not yet: ") != std::string::npos);
    CHECK(b.reply("beastmaster.journal").find("Odd one") != std::string::npos);
}

TEST_CASE("legend: called and looked at, a tamed one is named once") {
    BeastRig b;
    b.reply("beastmaster.give stormcrest");
    b.reply("beastmaster.active stormcrest");
    CHECK(b.reply("beastmaster.call stormcrest") == "Stormcrest the legendary wolf comes.");
}

TEST_CASE("legend: with the setting at 0 none comes; a legend's young one is of its family's plain kind; the journal marks it") {
    RollRig off({{"wild_legend_pct", "0"}});
    walked(off);
    off.roll(0.1899);  // the last of the rolls an animal of ours comes at
    game_wolf(off, 50, 0, -40);
    off.seconds(12);
    REQUIRE(off.r.fake.spawns.size() == 1);
    CHECK(guid_text(off.r.fake.spawns[0].guid) == kFoxTemplate);
    BeastRig b;
    b.reply("beastmaster.give stormcrest");
    CHECK(b.reply("beastmaster.journal wolf").find("\n[x] Stormcrest (legendary)") != std::string::npos);
    CHECK(b.reply("beastmaster.journal lion").find("\n[ ] Sunmane (legendary)") != std::string::npos);
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"young\", \"test\", function()\n"
                "  local seen = {}\n"
                "  for i = 0, 39 do local n = 0\n"
                "    seen[require(\"breeding\").inherit({ species = \"stormcrest\" }, { species = \"white_wolf\" }, function() n = n + 1 return n == 1 and i % 2 * 0.6 or (i / 40) end).species] = true end\n"
                "  emf.reply((seen.stormcrest and \"a legend\" or \"none\") .. (seen.wolf and \", wolves\" or \"\"))\n"
                "end)\n");
    CHECK(b.reply("beastmaster.young") == "none, wolves");
}

TEST_CASE("wilds alpha: tamed it keeps its size, has a good quirk for sure, is no stronger than its kind, and is saved") {
    RollRig b({{"natures", "1"}});
    walked(b);
    b.roll(0.045);
    game_wolf(b, 50, 0, -40);
    component<ecs::DamageMod>(b.r.fake, 1234).dataStorage[2] = 2.0f;
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.78f;
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 1);
    b.beast(1234, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.78f;
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.inspect").find("Alpha fox") != std::string::npos);
    b.roll(0.99);  // no quirk by chance
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    CHECK(b.noted("You tamed an alpha fox: Fox"));
    CHECK(b.noted("New in your journal: 1 of "));
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.0 * 1.25 * 1.25).epsilon(0.11));  // its role; a nature may add 10 %
    b.seconds(2);
    const std::string saved = b.saved();
    CHECK(saved.find("l 0x00000000000000aa Fox") != std::string::npos);
    CHECK(saved.find("p 0x00000000000000aa t 0x00000000000000aa Fox") != std::string::npos);
    CHECK(saved.find("n 0x00000000000000aa ") != std::string::npos);
    const auto n = saved.find("n 0x00000000000000aa ");
    CHECK(saved.substr(n, saved.find('\n', n) - n).find(" - ") == std::string::npos);  // a quirk
    // called again after a load: its size on top of its kind's
    write(b.data, saved);
    b.r.fake.session = 2;
    fire_load(1);
    b.r.fake.spawns.clear();
    b.spawnable(4);
    b.seconds(5);
    b.reply("beastmaster.call Fox");
    b.seconds(2);
    REQUIRE_FALSE(b.r.fake.spawns.empty());
    CHECK(scale_given(b.r.fake.spawns.back()) == doctest::Approx(0.65 * 1.2));
}

TEST_CASE("nature: an alpha's sure quirk is a good one, whatever the roll") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"test_alpha\", \"\", function(w, a)\n"
                "  local nat, bad, none = require(\"nature\"), 0, 0\n"
                "  for i = 0, 99 do\n"
                "    local x = { species = \"wolf\", alpha = true }\n"
                "    nat.roll(x, function() return i / 100 end)\n"
                "    local q = x.quirks[1] and nat.find_quirk(x.quirks[1])\n"
                "    if not q then none = none + 1 elseif q.bad then bad = bad + 1 end\n"
                "  end\n"
                "  emf.reply(string.format(\"bad %d none %d\", bad, none))\n"
                "end)\n");
    CHECK(b.reply("beastmaster.test_alpha") == "bad 0 none 0");
}

TEST_CASE("wilds swap: never in view (25 m of a player), near a base, hurt, one of our packs' (a size), or not wild") {
    RollRig b;
    flame_altar(b, 900, -100, 0);
    b.seconds(32);  // the stables' search of the world (every 30 s) knows the altar
    walked(b);
    b.roll(0.01);
    game_wolf(b, 50, 0, -20);  // 20 m from player 1
    game_wolf(b, 51, -100, -30);  // 30 m from the altar
    game_wolf(b, 52, 0, -60);
    b.r.fake.attrs[{52, EMF_ATTR_HEALTH}] = 60;  // hurt (in a fight)
    game_wolf(b, 53, 0, -80);
    component<ecs::ScaleComponent>(b.r.fake, 53).uniformScale = 1.4f;  // the bear pack's bear runs the wolf's graph
    b.beast(54, kWolfGraph, 0, -100, kScavenger, 100, 100);  // a scavengers' hound
    b.seconds(25);
    CHECK(b.r.fake.spawns.empty());
    CHECK(b.r.fake.destroyed.empty());
}

TEST_CASE("wilds swap: creatures about the host as they arrive stay the game's, also when the client names them at once") {
    RollRig b;
    for (uint32_t p : {1u, 2u}) remove_entity(b.r.fake, p);  // loading: the players are not in the world yet
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);  // the first walk finds nobody
    add_player(b.r.fake, 1, 0xAA, 0, 10, 0);  // the players arrive
    add_player(b.r.fake, 2, 0xBB, 30, 10, 0);
    for (uint32_t p : {1u, 2u}) {
        component<ecs::Faction>(b.r.fake, p).faction = static_cast<emf::gen::FactionType>(7);
        add_entity(b.r.fake, p);
    }
    b.roll(0.01);
    b.spawnable(1);
    game_wolf(b, 50, 0, -40);  // streams in with the host
    const auto model = guid_bytes("91e2d4cc-01c9-4203-a92e-b08769364522");
    for (int i = 0; i < 25 * 60; ++i) {
        b.r.fake.templates[{ecs::ModelResource::kHash, 50}] = model;
        b.host->tick(kClient);
        b.r.fake.templates.erase({ecs::ModelResource::kHash, 50});
        b.r.fake.tick += 1;
        b.host->tick(kServer);
    }
    CHECK(!swapped(b, 50));
}

TEST_CASE("wilds swap: a player who joined while a walk runs counts for the 25 m rule (no swap in view)") {
    RollRig b;
    walked(b);
    b.roll(0.01);
    game_wolf(b, 50, 200, 200);  // first in the walk's list
    for (uint32_t i = 0; i < 1100; ++i) add_entity(b.r.fake, 20000 + i);  // props: the walk takes three steps
    join_player(b, 200, 195);  // last in the list, 5 m from the wolf
    const auto model = guid_bytes("91e2d4cc-01c9-4203-a92e-b08769364522");
    for (int i = 0; i < 25 * 60; ++i) {
        b.r.fake.templates[{ecs::ModelResource::kHash, 50}] = model;
        b.host->tick(kClient);
        b.r.fake.templates.erase({ecs::ModelResource::kHash, 50});
        b.r.fake.tick += 1;
        b.host->tick(kServer);
    }
    CHECK(!swapped(b, 50));
}

TEST_CASE("wilds swap: what the world had when it loaded stays the game's") {
    RollRig b;
    for (uint32_t p : {1u, 2u}) component<ecs::Faction>(b.r.fake, p).faction = static_cast<emf::gen::FactionType>(7);
    b.roll(0.01);
    game_wolf(b, 50, 0, -40);  // there when the world loads
    b.r.fake.session = 2;
    fire_load(1);
    b.spawnable(1);
    b.seconds(30);
    CHECK(b.r.fake.spawns.empty());
}

TEST_CASE("wilds swap: a creature on the id when its roll comes is checked again (the game gives ids out again)") {
    // the frame its swap comes in a plain run; then the same run with the wolf's id taken by a called beast meanwhile
    auto run = [](int change_at) {
        RollRig b;
        walked(b);
        b.roll(0.10);
        game_wolf(b, 50, 0, -40);
        for (int i = 0; i < 15 * 60; ++i) {
            if (i == change_at) component<ecs::Faction>(b.r.fake, 50).faction = static_cast<emf::gen::FactionType>(11);
            b.r.fake.tick += 1;
            b.host->tick(kServer);
            if (swapped(b, 50)) return i;
        }
        return -1;
    };
    const int at = run(-1);
    REQUIRE(at > 60);
    CHECK(run(at - 30) == -1);  // between the walk that found it and its roll (a second later)
}

TEST_CASE("wilds swap: without the wilds pack nothing is taken out, and it stops trying (one log line)") {
    RollRig b;
    walked(b);
    b.roll(0.10);
    b.r.fake.missing_templates.insert(guid_bytes(kFoxTemplate));
    game_wolf(b, 50, 0, -40);
    b.seconds(12);
    CHECK(!swapped(b, 50));
    game_wolf(b, 51, 0, -60);
    b.seconds(12);
    CHECK(!swapped(b, 51));
    CHECK(logged(b.r.fake, "wilds pack") == 1);
}

TEST_CASE("wilds swap: the fox in a wolf's place is tamed as a fox; a creature at a fox's size it did not put there is not") {
    RollRig b;
    walked(b);
    b.roll(0.10);
    game_wolf(b, 50, 0, -40);
    b.seconds(12);
    REQUIRE(swapped(b, 50));
    b.beast(1234, kWolfGraph, 0, 5, kWildBeast, 20, 100);  // beaten down, in front of player 1 (it runs the wolf's graph)
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.65f;
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    CHECK(b.reply("beastmaster.list").find("1. Fox - fox, loyalty 1, out") != std::string::npos);

    BeastRig c;  // the same creature that no swap made (a script reload forgot the list): nothing to tame
    c.beast(60, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(c.r.fake, 60).uniformScale = 0.65f;
    c.look(1, 0, 10.5, 0, 0);
    CHECK(c.reply("beastmaster.tame").find("Taming") == std::string::npos);

    // the brown bear is drawn at 1.0, but with a ScaleComponent, which the game's sabretooths do not have
    BeastRig d;
    d.beast(61, kSabreGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(d.r.fake, 61).uniformScale = 1.0f;
    d.look(1, 0, 10.5, 0, 0);
    CHECK(d.reply("beastmaster.tame").find("Taming") == std::string::npos);
    BeastRig e;  // a game sabretooth (no ScaleComponent) is one
    e.beast(62, kSabreGraph, 0, 5, kWildBeast, 20, 100);
    e.look(1, 0, 10.5, 0, 0);
    CHECK(e.reply("beastmaster.tame").find("Taming the sabretooth") != std::string::npos);
}

TEST_CASE("wilds swap: a fox from beastmaster.spawn can be tamed too (the list knows it)") {
    BeastRig b;
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.spawn fox").find("entity 1234") != std::string::npos);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kFoxTemplate);
    b.beast(1234, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.65f;
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    CHECK(b.reply("beastmaster.list").find("1. Fox - fox, loyalty 1, out") != std::string::npos);
}

TEST_CASE("wilds swap: a game goat is now and then our goat, which is never tamed (it cannot fight)") {
    RollRig b;
    walked(b);
    b.roll(0.10);
    b.beast(50, kGoatGraph, 0, -40, kWildlife, 100, 100);
    b.seconds(12);
    REQUIRE(b.r.fake.spawns.size() == 1);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kWildsGoatTemplate);
    b.beast(1234, kGoatGraph, 0, 5, kWildlife, 20, 100);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 1.0f;
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.tame").find("Taming") == std::string::npos);
}

TEST_CASE("wilds swap: on the host the client world's model tells a snow sabretooth from a sabretooth") {
    // the server world has no render models for creatures; the host's client world has, on the same entity ids
    auto run = [](bool snow) {
        RollRig b;
        walked(b);
        b.roll(0.01);
        b.beast(50, kSabreGraph, 0, -40, kWildBeast, 100, 100);
        const auto model = guid_bytes(kSnowSabretoothModel);
        for (int i = 0; i < 15 * 60; ++i) {
            if (snow) b.r.fake.templates[{ecs::ModelResource::kHash, 50}] = model;
            b.host->tick(kClient);
            b.r.fake.templates.erase({ecs::ModelResource::kHash, 50});
            b.r.fake.tick += 1;
            b.host->tick(kServer);
        }
        REQUIRE(b.r.fake.spawns.size() == 1);
        return guid_text(b.r.fake.spawns[0].guid);
    };
    CHECK(run(true) == kSnowBearTemplate);    // the snow sabretooth's colours: snow bear, snow leopard, snow lynx
    CHECK(run(false) == kBlackBearTemplate);  // no model known: the sabretooth's (black bear first)
}

// ---- the pack camel and the craftable harness and saddle (the wilds pack's items) ----

TEST_CASE("pack beast: the pack camel is a pack beast too; one pack beast per player, whichever kind") {
    BeastRig b;
    CHECK(has(b.reply("beastmaster.give packcamel"), "added Pack camel (pack camel)"));
    CHECK(has(b.reply("beastmaster.give packllama"), "you have a pack beast already (Pack camel)"));
    CHECK(has(b.reply("beastmaster.give packcamel"), "you have a pack beast already (Pack camel)"));
    CHECK(has(b.reply("beastmaster.pack"), "Pack camel"));  // called: its own slot
}

TEST_CASE("pack beast: with none, beastmaster.pack takes a Llama Harness from the bag and gives a pack llama") {
    BeastRig b;
    constexpr uint32_t kHarness = 9101, kSaddle = 9102;
    b.r.fake.item_names[kHarness] = "Item_Beastmaster_Llama_Harness";
    b.r.fake.item_names[kSaddle] = "Item_Beastmaster_Camel_Saddle";
    b.reply("beastmaster.pack");
    REQUIRE(b.r.fake.takes.size() == 1u);
    EmfItemsRequest t = b.r.fake.takes.back();
    CHECK(t.item == kHarness);
    CHECK(t.count == 1u);
    CHECK(t.entity == 1u);
    t.cb(kServer, t.entity, t.item, t.count, 1, t.user);  // the harness was taken
    b.seconds(1);
    CHECK(has(b.reply("beastmaster.list"), "Pack llama"));
    CHECK(b.noted("You put the harness on a pack llama"));
}

TEST_CASE("pack beast: no harness, then a Camel Saddle gives a pack camel; neither says how to get one") {
    BeastRig b;
    constexpr uint32_t kHarness = 9101, kSaddle = 9102;
    b.r.fake.item_names[kHarness] = "Item_Beastmaster_Llama_Harness";
    b.r.fake.item_names[kSaddle] = "Item_Beastmaster_Camel_Saddle";
    b.reply("beastmaster.pack");
    REQUIRE(b.r.fake.takes.size() == 1u);
    EmfItemsRequest t = b.r.fake.takes.back();
    t.cb(kServer, t.entity, t.item, t.count, 0, t.user);  // no harness in the bag: the saddle is asked for next
    REQUIRE(b.r.fake.takes.size() == 2u);
    t = b.r.fake.takes.back();
    CHECK(t.item == kSaddle);
    t.cb(kServer, t.entity, t.item, t.count, 1, t.user);
    b.seconds(1);
    CHECK(has(b.reply("beastmaster.list"), "Pack camel"));

    BeastRig c;  // neither
    c.r.fake.item_names[kHarness] = "Item_Beastmaster_Llama_Harness";
    c.r.fake.item_names[kSaddle] = "Item_Beastmaster_Camel_Saddle";
    c.reply("beastmaster.pack");
    t = c.r.fake.takes.back();
    t.cb(kServer, t.entity, t.item, t.count, 0, t.user);
    t = c.r.fake.takes.back();
    t.cb(kServer, t.entity, t.item, t.count, 0, t.user);
    CHECK(c.r.fake.takes.size() == 2u);  // the game knows no Mule Harness (the wilds pack 1.0.0): not asked for
    c.seconds(1);
    CHECK(c.noted("You have no pack beast: craft a Llama Harness, a Camel Saddle or a Mule Harness at the Workbench"));
    CHECK_FALSE(has(c.reply("beastmaster.list"), "Pack"));
}

TEST_CASE("pack beast: no harness and no saddle, then a Mule Harness gives a pack mule (llama, camel, mule)") {
    BeastRig b;
    constexpr uint32_t kHarness = 9101, kSaddle = 9102, kMule = 9103;
    b.r.fake.item_names[kHarness] = "Item_Beastmaster_Llama_Harness";
    b.r.fake.item_names[kSaddle] = "Item_Beastmaster_Camel_Saddle";
    b.r.fake.item_names[kMule] = "Item_Beastmaster_Mule_Harness";
    b.reply("beastmaster.pack");
    for (const uint32_t asked : {kHarness, kSaddle}) {
        REQUIRE(!b.r.fake.takes.empty());
        EmfItemsRequest t = b.r.fake.takes.back();
        CHECK(t.item == asked);
        t.cb(kServer, t.entity, t.item, t.count, 0, t.user);  // not in the bag
    }
    REQUIRE(b.r.fake.takes.size() == 3u);
    EmfItemsRequest t = b.r.fake.takes.back();
    CHECK(t.item == kMule);
    t.cb(kServer, t.entity, t.item, t.count, 1, t.user);
    b.seconds(1);
    CHECK(has(b.reply("beastmaster.list"), "Pack mule"));
    CHECK(b.noted("You put the harness on a pack mule"));
    CHECK(has(b.reply("beastmaster.give packcamel"), "you have a pack beast already (Pack mule)"));

    BeastRig c;  // none of the three in the bag
    c.r.fake.item_names[kHarness] = "Item_Beastmaster_Llama_Harness";
    c.r.fake.item_names[kSaddle] = "Item_Beastmaster_Camel_Saddle";
    c.r.fake.item_names[kMule] = "Item_Beastmaster_Mule_Harness";
    c.reply("beastmaster.pack");
    for (size_t asked = 1; asked <= 3; ++asked) {
        REQUIRE(c.r.fake.takes.size() == asked);
        t = c.r.fake.takes.back();
        t.cb(kServer, t.entity, t.item, t.count, 0, t.user);
    }
    CHECK(c.r.fake.takes.size() == 3u);
    c.seconds(1);
    CHECK(c.noted("You have no pack beast: craft a Llama Harness, a Camel Saddle or a Mule Harness at the Workbench"));
}

TEST_CASE("pack beast: without the wilds pack's items (the game knows no harness) beastmaster.pack says the pack is needed") {
    BeastRig b;  // no item names: emf.take refuses an item name the game does not know
    CHECK(has(b.reply("beastmaster.pack"), "the wilds pack (\"Beastmaster: wilds\" in the launcher)"));
    CHECK(b.r.fake.takes.empty());
}

TEST_CASE("pack beast (review): a take the core refuses says the bag could not be checked") {
    BeastRig b;
    b.r.fake.item_names[9101] = "Item_Beastmaster_Llama_Harness";
    b.r.fake.item_names[9102] = "Item_Beastmaster_Camel_Saddle";
    b.r.fake.take_refused = true;
    CHECK(has(b.reply("beastmaster.pack"), "Your bag could not be checked just now; try again."));
}

TEST_CASE("pack beast (review): a second press while the harness is taken does not say there is no pack beast") {
    BeastRig b;
    b.r.fake.item_names[9101] = "Item_Beastmaster_Llama_Harness";
    b.r.fake.item_names[9102] = "Item_Beastmaster_Camel_Saddle";
    b.reply("beastmaster.pack");
    b.reply("beastmaster.pack");  // pressed again before the answer
    REQUIRE(b.r.fake.takes.size() == 2u);
    EmfItemsRequest first = b.r.fake.takes[0], second = b.r.fake.takes[1];
    first.cb(kServer, first.entity, first.item, first.count, 1, first.user);  // the one harness
    second.cb(kServer, second.entity, second.item, second.count, 0, second.user);
    b.seconds(1);
    CHECK(b.r.fake.takes.size() == 2u);  // no saddle asked for: a pack beast came meanwhile
    CHECK(b.noted("You put the harness on a pack llama"));
    CHECK_FALSE(b.noted("You have no pack beast"));
}

// ---- the first pack beast from the Beasts window (1.35) ----
namespace {
constexpr uint32_t kLlamaHarness = 9101, kCamelSaddle = 9102;
// The game knows the harness and the saddle; player `p` carries one `item` (0: neither).
void carries(BeastRig& b, uint32_t p, uint32_t item) {
    b.r.fake.item_names[kLlamaHarness] = "Item_Beastmaster_Llama_Harness";
    b.r.fake.item_names[kCamelSaddle] = "Item_Beastmaster_Camel_Saddle";
    bag_of(b, p, 5000 + p);
    in_bag(b, 5000 + p, 0, 0x111, 7);
    if (item) in_bag(b, 5000 + p, 3, item, 1);
}
void answer_take(BeastRig& b, uint32_t taken) {
    const EmfItemsRequest t = b.r.fake.takes.back();
    t.cb(kServer, t.entity, t.item, t.count, taken, t.user);
}
}  // namespace

TEST_CASE("first pack beast: with a harness in the bag the Beasts window offers Call; it takes the harness and the beast comes") {
    BeastRig b;
    three_beasts(b);
    carries(b, 1, kLlamaHarness);
    b.spawnable(1);
    at_stable(b);
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(shows(shown(b), "Pack beast"));
    CHECK(shows(shown(b), "Your harness makes a pack llama."));
    REQUIRE(text_at(shown(b), "pack") == "Call");
    click(b, "pack");
    REQUIRE(b.r.fake.takes.size() == 1u);
    CHECK(b.r.fake.takes[0].item == kLlamaHarness);
    CHECK(b.r.fake.takes[0].entity == 1u);
    CHECK_FALSE(shows(shown(b), "You look in your bag"));  // the answer is a message; a line here would stay
    in_bag(b, 5001, 3, 0, 0);
    answer_take(b, 1);
    b.seconds(1);
    CHECK(b.r.fake.spawns.size() == 1u);
    CHECK(b.noted("You put the harness on a pack llama. Pack llama the pack llama comes."));
    CHECK(text_at(shown(b), "pack") == "Dismiss");
}

TEST_CASE("first pack beast: with nothing for one in the bag, or without the wilds pack, the window has no Pack beast part") {
    BeastRig b;
    three_beasts(b);
    carries(b, 1, 0);
    at_stable(b);
    press(b, kE);
    CHECK_FALSE(shows(shown(b), "Pack beast"));
    CHECK(row_at(shown(b), "pack") == -1);
    in_bag(b, 5001, 3, kCamelSaddle, 1);  // one crafted meanwhile: the open window follows
    b.seconds(2);
    CHECK(shows(shown(b), "Your saddle makes a pack camel."));
    CHECK(text_at(shown(b), "pack") == "Call");

    BeastRig c;  // the game knows no such item: not asked for each second
    three_beasts(c);
    at_stable(c);
    press(c, kE);
    c.seconds(50);
    CHECK_FALSE(shows(shown(c), "Pack beast"));
    CHECK(c.r.fake.item_lookups["Item_Beastmaster_Llama_Harness"] <= 2);
}

TEST_CASE("first pack beast: one that cannot come at once is kept, and the message says how to call it") {
    BeastRig b;
    carries(b, 1, kCamelSaddle);
    b.r.fake.attrs[{1u, EMF_ATTR_MANA}] = 1;
    b.reply("beastmaster.pack");
    answer_take(b, 0);  // no harness
    answer_take(b, 1);  // the saddle
    b.seconds(1);
    CHECK(b.r.fake.spawns.empty());
    CHECK(b.noted("You put the saddle on a pack camel. Not enough mana"));
    CHECK(b.noted("Call it in the Beasts window or with /beastmaster pack."));
    CHECK(has(b.reply("beastmaster.list"), "Pack camel"));
}

TEST_CASE("first pack beast net: a joined player's window offers Call for the harness in their own bag, not the host's") {
    BeastRig b({}, true);
    carries(b, 1, kCamelSaddle);
    joined_at_stable(b);
    REQUIRE(!sent_to(b, 2).empty());
    CHECK(sent_to(b, 2).back().find("Pack beast") == std::string::npos);
    carries(b, 2, kLlamaHarness);
    b.seconds(2);
    relay_down(b, 2);
    REQUIRE(!b.r.fake.window_updates.empty());
    CHECK(shows(b.r.fake.window_updates.back(), "Your harness makes a pack llama."));
    client_click(b, "pack");
    relay_up(b, 2, 0xBB);
    REQUIRE(b.r.fake.takes.size() == 1u);
    CHECK(b.r.fake.takes[0].entity == 2u);
    CHECK(b.r.fake.takes[0].item == kLlamaHarness);
    answer_take(b, 1);
    CHECK(has(b.reply("beastmaster.list", 2, 0xBB), "Pack llama"));
    CHECK_FALSE(has(b.reply("beastmaster.list"), "Pack llama"));
}

// census.lua: a big world (more entities than its SLICE of 3000 a step) is looked at a slice per step; the rig's
// seconds() is one step each.
namespace {
void crowd(BeastRig& b, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) b.r.fake.entities.push_back(100000 + i);  // props and the rest: no Faction
}
}  // namespace

TEST_CASE("census: in a big world a joined player's beast is still leashed back to them, and a fight's hits walk no entities") {
    BeastRig b;
    crowd(b, 10000);
    CHECK(b.reply("beastmaster.as #2 give wolf") == "added Wolf (wolf) to your collection");
    b.spawnable(1);
    REQUIRE(b.reply("beastmaster.call Wolf", 2, 0xBB).find("comes") != std::string::npos);
    b.seconds(6);                       // two passes of 4 steps at most: player 2 is known
    place(b.r.fake, 1234, 170, 10, 0);  // 140 m from player 2: back at once
    b.seconds(2);
    REQUIRE(teleports_of(b.r.fake, 1234) >= 1);
    const EmfTeleport& tp = b.r.fake.teleports.back();
    CHECK(std::abs(tp.x - 30.0) + std::abs(tp.z - 0.0) <= 9.0);  // beside player 2 at (30, 10, 0)
    place(b.r.fake, 1234, 32, 10, 0);  // it arrived
    // a monster at 20 % that the wolf bites 40 times in one step: the hits look up the owner, never the whole world
    b.beast(60, "00000000-0000-0000-0000-000000000099", 30, 6, 4, 20, 100);
    b.seconds(1);
    const size_t walks = b.r.fake.for_each_calls;
    for (int i = 0; i < 40; ++i) deliver(b.r.fake, "HitEvent", hit_event(1234, 60));
    b.seconds(1);
    CHECK(b.r.fake.for_each_calls - walks <= 2);  // the census's own pass and one other slice walk at most
    REQUIRE(b.r.fake.damages.size() == 1);        // the killing blow is still its owner's
    CHECK(b.r.fake.damages[0] == std::make_tuple(2u, 60u, 20));
}

TEST_CASE("census: in a big world taming finds a beast once a pass saw it, also one that came after the world loaded") {
    BeastRig b;
    crowd(b, 10000);
    b.look(1, 0, 10.5, 0, 0);
    b.seconds(6);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);  // came after the passes so far
    b.seconds(10);                                       // the pass under way, and the next (4 steps each)
    const std::string tame = b.reply("beastmaster.tame");
    INFO(tame);
    CHECK(tame.find("Taming") != std::string::npos);
}

TEST_CASE("census: a creature at a gallop is found near a player also when a pass over the world takes long") {
    for (int phase = 0; phase < 7; ++phase) {  // a pass is 7 steps here, a second each
        CAPTURE(phase);
        BeastRig b;
        b.look(1, 0, 10.5, 0, 0);
        b.beast(50, kWolfGraph, 0, 133, kWildBeast, 20, 100);
        crowd(b, 10000);
        b.seconds(20 + phase);
        for (double z = 117; z >= 5; z -= 16) {
            place(b.r.fake, 50, 0, 10, z);
            b.seconds(1);
        }
        CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    }
}

TEST_CASE("census: a clock that jumps far ahead does not make a search near a player go over the whole map") {
    BeastRig b;
    crowd(b, 10000);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    b.seconds(20);
    b.r.fake.tick += 60u * 60000000u;  // nearly two years
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(250));  // longer: the Lua host pauses the mod
}

TEST_CASE("census: in a big world an id the game gives out again is soon known for what it is now") {
    for (uint32_t id = 100005; id < 100009; ++id) {  // each of the four parts a pass asks anew about
        CAPTURE(id);
        BeastRig b;
        crowd(b, 4000);
        b.look(1, 0, 10.5, 0, 0);
        b.seconds(30);
        b.beast(id, kWolfGraph, 0, 5, kWildBeast, 20, 100);  // a prop's id until now, and never out of the list
        b.steps(6 * 60);
        CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    }
}

// A server that is slow (10 steps a second) goes over more of the world in each step: as soon known as at 60.
TEST_CASE("census: at 10 steps a second a creature in a big world is known as soon as at 60, on a new id or a known prop's") {
    for (uint32_t id : {50u, 100005u, 100006u, 100007u, 100008u}) {
        CAPTURE(id);
        BeastRig b;
        crowd(b, 60000);
        b.look(1, 0, 10.5, 0, 0);
        b.steps(300, 6);
        b.beast(id, kWolfGraph, 0, 5, kWildBeast, 20, 100);
        b.steps(id == 50 ? 35 : 65, 6);
        CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    }
}

TEST_CASE("census: in a big world whose list changes its order, loses a long run and gets a new one every creature stays known") {
    BeastRig b;
    crowd(b, 12000);
    b.look(1, 0, 10.5, 0, 0);
    b.steps(300);
    auto& ids = b.r.fake.entities;
    auto known = [&](uint32_t id) {
        b.beast(id, kWolfGraph, 0, 5, kWildBeast, 20, 100);
        b.steps(6 * 60);
        const bool found = says(b.reply("beastmaster.tame"), "Taming");
        b.reply("beastmaster.tame");
        remove_entity(b.r.fake, id);
        b.steps(120);
        return found;
    };
    CHECK(known(50));
    ids.erase(ids.begin() + 3000, ids.begin() + 6000);  // a place streams out
    b.steps(60);
    CHECK(known(104000));                               // its id given out again, at the end of the list
    std::vector<uint32_t> more;
    for (uint32_t i = 0; i < 2000; ++i) more.push_back(200000 + i);
    ids.insert(ids.begin() + 1000, more.begin(), more.end());  // another streams in
    b.steps(60);
    CHECK(known(200500));
    std::reverse(ids.begin(), ids.end());  // the game's table grew
    b.steps(60);
    CHECK(known(100100));
}

TEST_CASE("census: in a big world whose list lost many short runs a pass looks through the whole of the last list a few times only") {
    BeastRig b;
    crowd(b, 12000);
    b.look(1, 0, 10.5, 0, 0);
    b.steps(600);
    StepCount count(*b.host, b.id);
    auto two_seconds = [&] {
        count.clear();
        for (int i = 0; i < 120; ++i) {
            b.steps(1);
            count.end_step();
        }
        return count.average(&StepCost::lua) * 120;
    };
    const double quiet = two_seconds();
    auto& ids = b.r.fake.entities;
    std::vector<uint32_t> left;
    for (size_t i = 0; i < ids.size(); ++i)
        if (i < 5000 || i >= 11400 || i / 40 % 2) left.push_back(ids[i]);  // 80 runs of 40
    ids = left;
    const double torn = two_seconds();
    CAPTURE(quiet);
    CHECK(torn - quiet < 1500000);
    b.beast(105100, kWolfGraph, 0, 5, kWildBeast, 20, 100);  // one of those that stayed
    b.steps(6 * 60);
    CHECK(says(b.reply("beastmaster.tame"), "Taming"));
}

TEST_CASE("census: in a small world a creature counts at once, as before") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.seconds(2);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    CHECK(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
}

TEST_CASE("beastmaster.perf: times each part of the world step while on") {
    BeastRig b;
    CHECK(b.reply("beastmaster.perf").find("No timings yet") != std::string::npos);
    CHECK(b.reply("beastmaster.perf on").find("are on") != std::string::npos);
    b.seconds(3);
    const std::string t = b.reply("beastmaster.perf off");
    INFO(t);
    CHECK(t.find("Beastmaster's timings over") != std::string::npos);
    CHECK(t.find("\nwhole step: worst") != std::string::npos);  // first, then the 8 slowest parts (a reply has room)
    CHECK(std::count(t.begin(), t.end(), '\n') == 9);
    CHECK(t.find(": worst") != t.rfind(": worst"));
    b.seconds(1);
    CHECK(b.reply("beastmaster.perf").find("(off;") != std::string::npos);
}

// ---- what a step costs (1.34.0): a busy world, counted in calls (lua_step_count.h), not in time ----
namespace {
// Four players (16 beasts each, four out), a Large Stable, a Training Grounds and a Breeding Den in player 1's base,
// `props` props, `animals` wild animals and `foes` monsters spread over a square kilometre; player 4 is away from the
// base, two monsters on their beasts.
struct BusyWorld : BeastRig {
    static constexpr uint32_t kProps = 100000, kAnimals = 50000, kFoes = 60000, kVillagers = 70000, kHitters = 80000;
    uint32_t setup = 0, gone = 0;  // the spawns and the taken out ones seen so far
    std::vector<uint8_t> creature_parts[1];

    BusyWorld(uint32_t props, uint32_t animals, uint32_t foes)
        : BeastRig({{"tips", "true"}, {"welcome", "true"}, {"happiness", "true"}, {"armour", "true"}, {"abilities", "true"},
                    {"tactics", "true"}, {"effects", "true"}, {"natures", "true"}, {"notes_at", "box"}, {"collection_max", "16"},
                    {"beast_markers", "true"}, {"stable_markers", "true"}},
                   true) {
        Fake& f = r.fake;
        add_player(f, 3, 0xCC, 12, 10, 12);
        add_player(f, 4, 0xDD, 300, 10, 0);
        place(f, 2, 14, 10, 0);
        for (uint32_t p = 1; p <= 4; ++p) {
            component<ecs::Level>(f, p).dataStorage[0] = 30;
            if (p > 2) f.entities.push_back(p);
            f.attrs[{p, EMF_ATTR_MANA}] = f.attrs[{p, EMF_ATTR_MAX_MANA}] = 100;
            f.attrs[{p, EMF_ATTR_HEALTH}] = f.attrs[{p, EMF_ATTR_MAX_HEALTH}] = 100;
        }
        auto at = [](uint32_t i, uint32_t salt) {  // -500 .. 500, the same every run
            return static_cast<double>((i * 2654435761u + salt * 40503u) % 100000u) / 100.0 - 500.0;
        };
        const auto fence = guid_bytes("2ff37fdb-4bf7-4074-a8c9-b75f47511d24");
        for (uint32_t i = 0; i < props; ++i) {
            const uint32_t id = kProps + i;
            place(f, id, at(i, 1), 10, at(i * 7 + 3, 2));
            f.templates[{ecs::ModelResource::kHash, id}] = fence;
            f.entities.push_back(id);
        }
        for (uint32_t i = 0; i < animals; ++i) wild(kAnimals + i, i % 3 ? kWolfGraph : "00000000-0000-0000-0000-000000000099",
                                                    at(i, 3), at(i * 5 + 1, 4), i % 3 ? kWildBeast : kWildlifeAnimal);
        for (uint32_t i = 0; i < foes; ++i) wild(kFoes + i, "00000000-0000-0000-0000-000000000098", at(i, 5), at(i * 3 + 2, 6), kSkeletonFoe);
        for (uint32_t i = 0; i < 20; ++i) villager_at(*this, kVillagers + i, at(i, 7) / 25, at(i, 8) / 25);
        fire_at(*this, 990, 4, 4);
        flame_altar(*this, 900, 0, 0);
        stable_prop(*this, 950, 10, 10, 0, kLargeOwnStableModel);
        stable_prop(*this, 960, -10, 10, 10, kTraining);
        stable_prop(*this, 970, -12, 10, -10, kDen);
        for (uint32_t i = 0; i < 2; ++i) wild(kHitters + i, "00000000-0000-0000-0000-000000000098", 303 + i, 3, kSkeletonFoe);

        std::string save = "d -12.0 10.0 -10.0 -\n";
        const char* accounts[] = {"0x00000000000000aa", "0x00000000000000bb", "0x00000000000000cc", "0x00000000000000dd"};
        const char* modes[] = {"defending", "aggressive", "assist", "aggressive"};
        const char* kinds[] = {"wolf", "boar", "hound", "sabretooth"};
        for (int p = 0; p < 4; ++p) {
            const std::string a = accounts[p];
            save += "m " + a + " " + modes[p] + "\n";
            for (int i = 0; i < 16; ++i) {
                const std::string name = "B" + std::to_string(p) + "x" + std::to_string(i);
                save += "b " + a + " " + kinds[i % 4] + " 0 " + (i < 4 ? "1 " : "0 ") + name + "\n";
                save += "y " + a + " 100 " + name + "\n";
                if (i < 4) save += "a " + a + " " + name + "\nh " + a + " 1700 1 50 " + name + "\n";
                if (i == 4 || i == 5) save += "g " + a + " 0.5 -10.0,10.0,10.0 " + name + "\n";
                if (i == 6) save += "w " + a + " 20.00 -12.0,10.0,-10.0 " + name + "\n";
            }
        }
        write(data, save + "s 1\n");
        r.fake.session = 2;
        fire_load(1);
        ready(400);
    }
    static constexpr const char* kTraining = "bb3549a0-5088-4c3b-8057-3a7e48a59ad6";
    static constexpr const char* kDen = "d63cd8a8-cb0f-46f2-a0af-2fe66ecac1f7";
    void wild(uint32_t id, const char* graph, double x, double z, int faction) {
        Fake& f = r.fake;
        place(f, id, x, 10, z);
        auto g = guid_bytes(graph);
        g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
        f.templates[{ecs::AnimationGraphResourceComponent2::kHash, id}] = g;
        component<ecs::Faction>(f, id).faction = static_cast<emf::gen::FactionType>(faction);
        component<ecs::DynamicAggro>(f, id).allowTargetSwitches = true;
        component<ecs::SelectedTargets>(f, id);
        component<ecs::DynamicEnemy01BehaviorState>(f, id);
        f.attrs[{id, EMF_ATTR_HEALTH}] = f.attrs[{id, EMF_ATTR_MAX_HEALTH}] = 100;
        f.entities.push_back(id);
    }
    // The components the game gives the next `n` spawns (each in the world once it is spawned: play()).
    void ready(uint32_t n) {
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t id = r.fake.next_spawn_id + i;
            component<ecs::Faction>(r.fake, id).faction = static_cast<emf::gen::FactionType>(kWildBeast);
            component<ecs::Level>(r.fake, id).dataStorage[0] = 1;
            component<ecs::SpawnTime>(r.fake, id).spawnTime.value = kSpawnNs;
            component<ecs::DynamicEnemy01BehaviorState>(r.fake, id);
            component<ecs::DynamicAggro>(r.fake, id).allowTargetSwitches = true;
            component<ecs::SelectedTargets>(r.fake, id);
            r.fake.attrs[{id, EMF_ATTR_HEALTH}] = r.fake.attrs[{id, EMF_ATTR_MAX_HEALTH}] = 100;
        }
    }
    // The spawns come into the world, what was destroyed leaves it, the teleports asked for are carried out.
    void settle() {
        Fake& f = r.fake;
        const auto asked = std::move(f.teleports);
        f.teleports.clear();
        for (const EmfTeleport& t : asked) {
            if (f.components.count({ecs::CurrentTransform::kHash, t.entity})) place(f, t.entity, t.x, t.y, t.z);
            EmfTeleportResult done{sizeof(EmfTeleportResult), t.entity, EMF_TELEPORT_MOVED, EMF_TELEPORT_LAST, t.x, t.y, t.z, 0, ""};
            if (t.cb) t.cb(kServer, &done, t.user);
        }
        for (; setup < f.spawns.size(); ++setup) f.entities.push_back(f.next_spawn_id - static_cast<uint32_t>(f.spawns.size()) + setup);
        for (; gone < f.destroyed.size(); ++gone) leave(f.destroyed[gone]);
    }
    void leave(uint32_t id) {
        Fake& f = r.fake;
        for (auto* m : {&f.components, &f.templates})
            for (uint32_t h : {ecs::CurrentTransform::kHash, ecs::Faction::kHash, ecs::SpawnTime::kHash, ecs::PlayerState::kHash,
                               ecs::AnimationGraphResourceComponent2::kHash, ecs::DynamicAggro::kHash, ecs::SelectedTargets::kHash,
                               ecs::DynamicEnemy01BehaviorState::kHash, ecs::ModelResource::kHash})
                m->erase({h, id});
        f.attrs.erase({id, EMF_ATTR_HEALTH});
        f.entities.erase(std::remove(f.entities.begin(), f.entities.end(), id), f.entities.end());
    }
    // `n` steps of the server world and the host's client world (60 a second), `count` (or nullptr) told of each of the
    // server's (`client`: of the client's); every half second two monsters and two of player 4's beasts hit each other,
    // and player 3 walks up and down.
    void play(int n, StepCount* count = nullptr, bool client = false) {
        Fake& f = r.fake;
        for (int i = 0; i < n; ++i) {
            f.tick += 1;
            place(f, 3, 12, 10, 12 + std::abs(static_cast<int>(f.tick / 6 % 200) - 100) * 0.1);
            if (f.tick % 30 == 0) {
                for (uint32_t k = 0; k < 2; ++k) {
                    const uint32_t foe = kHitters + k, beast = fighter(k);
                    game_picks(*this, foe, beast ? beast : 4u);
                    f.attrs[{foe, EMF_ATTR_HEALTH}] = 100;
                    deliver(f, "HitEvent", hit_event(foe, beast ? beast : 4u));
                    if (beast) deliver(f, "HitEvent", hit_event(beast, foe));
                }
            }
            host->tick(kServer);
            if (count && client) count->skip();
            if (count && !client) count->end_step();
            host->tick(kClient);
            if (count && client) count->end_step();
            if (count && !client) count->skip();
            send_events();
            f.emitted.clear();
            settle();
        }
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
    }
    uint32_t fighter(uint32_t k) {  // player 4's beasts out stand by them: the k-th, 0 when none
        for (uint32_t id = 1234; id < r.fake.next_spawn_id; ++id) {
            auto it = r.fake.components.find({ecs::CurrentTransform::kHash, id});
            if (it == r.fake.components.end()) continue;
            const auto& t = *reinterpret_cast<const ecs::CurrentTransform*>(it->second.data());
            if (static_cast<double>(t.transform.position.x) / 4294967296.0 > 250 && k-- == 0) return id;
        }
        return 0;
    }
};
}  // namespace

// BM_STEP_COST=<props> prints the tables for a world of that many props (1: the test's own worlds). The limits are about
// a third over what a step took when they were written: a search of the whole world in one step, or the same search made
// twice, is far over them.
TEST_CASE("speed: a step in a busy world stays small, and in a huge one no slower") {
    const char* show = std::getenv("BM_STEP_COST");
    std::vector<uint32_t> worlds = {21000, 60000};
    if (show && std::atoi(show) > 1) worlds = {static_cast<uint32_t>(std::atoi(show))};
    for (const uint32_t props : worlds) {
        BusyWorld b(props, 2200, 800);
        StepCount count(*b.host, b.id);
        count.watch = show != nullptr;
        b.play(1900, &count);  // from the world's load on: the first searches and the searches every 30 s
        const std::string server = count.text("server world");
        if (show) std::printf("%s", server.c_str());
        INFO(server);
        const size_t all = b.r.fake.entities.size();
        CHECK(count.worst.calls < 3500);
        CHECK(count.worst.fields < 3000);
        CHECK(count.worst.lua < 230000);
        CHECK(count.worst.ids < all + 50);  // the world's ids copied once in a step at most
        CHECK(count.average(&StepCost::calls) < (props < 30000 ? 550 : 1100));
        CHECK(count.average(&StepCost::fields) < 450);
        CHECK(count.average(&StepCost::lua) < (props < 30000 ? 33000 : 60000));
        for (const auto& [name, p] : count.parts)
            if (name != "census") CHECK_MESSAGE(p.worst.calls < 1700, name, ": ", p.worst.calls, " calls in one step");

        count.clear();
        b.play(1200, &count, true);
        const std::string client = count.text("the host's client world");
        if (show) std::printf("%s", client.c_str());
        CHECK_MESSAGE(count.worst.calls < 700, client);
        CHECK_MESSAGE(count.average(&StepCost::calls) < 300, client);

        for (int i = 0; i < 200; ++i) b.host->tick(kClient);  // from here on someone else's game: the server world is silent
        count.clear();
        for (int i = 0; i < 1200; ++i) {
            b.r.fake.tick += 1;
            b.host->tick(kClient);
            count.end_step();
        }
        const std::string joined = count.text("a joined player's client world");
        if (show) std::printf("%s", joined.c_str());
        CHECK_MESSAGE(count.worst.calls < 700, joined);
        CHECK_MESSAGE(count.average(&StepCost::calls) < 300, joined);
    }
}

// Creatures come, fight and go, beasts are called and sent home, players come and go: what Beastmaster keeps by entity
// or account must not grow with them.
TEST_CASE("speed: nothing is kept for creatures, beasts and players that are gone") {
    BusyWorld b(3500, 30, 10);
    Fake& f = b.r.fake;
    b.play(120);
    uint32_t next = 200000;
    uint64_t guest = 0x1000;
    size_t moved = 0;
    auto second = [&] {
        for (; moved < f.moves.size(); ++moved) f.moves[moved].cb(kServer, static_cast<uint32_t>(moved + 1), EMF_MOVE_ARRIVED, f.moves[moved].user);
        f.tick += 60;
        b.host->tick(kServer);
        b.host->tick(kClient);
        b.send_events();
        f.emitted.clear();
        b.settle();
    };
    auto rounds = [&](int n) {
        for (int i = 0; i < n; ++i) {
            const uint32_t first = next, beast = b.fighter(0);
            REQUIRE(beast != 0);
            for (uint32_t k = 0; k < 40; ++k, ++next) {
                b.wild(next, k % 2 ? kWolfGraph : "57a2f080-1f1e-4d18-8170-2d80b756fe56", 302 + k * 0.2, 2, k % 4 ? kWildBeast : kSkeletonFoe);
                game_picks(b, next, k % 3 ? beast : 4u);
                deliver(f, "HitEvent", hit_event(next, k % 3 ? beast : 4u));
                deliver(f, "HitEvent", hit_event(beast, next));
                deliver(f, "HitEvent", hit_event(4, next));
                deliver(f, "HitEvent", hit_event(next, 1));
            }
            b.reply("beastmaster.dismiss B0x0");
            for (int k = 0; k < 4; ++k) second();
            for (uint32_t id = first; id < next; ++id) {
                if (id % 2) deliver(f, "EntityDiedEvent", died_event(id));  // the others just go
                b.leave(id);
            }
            f.player_info(4, 5, ++guest);  // a guest without beasts comes on entity 5
            component<ecs::PlayerState>(f, 5);
            component<ecs::Level>(f, 5).dataStorage[0] = 10;
            place(f, 5, 5, 10, 5);
            f.entities.push_back(5);
            for (int k = 0; k < 8; ++k) second();
            f.attrs[{1, EMF_ATTR_MANA}] = 100;
            const std::string called = b.reply("beastmaster.call B0x0");
            REQUIRE_MESSAGE(says(called, "comes"), called);
            b.leave(5);
            second();
        }
        for (int k = 0; k < 400; ++k) second();
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    };
    rounds(10);
    const auto before = lua_table_sizes(*b.host, b.id);
    rounds(30);
    std::map<std::string, std::string> keys;
    const auto after = lua_table_sizes(*b.host, b.id, &keys);
    CHECK(after.size() > 100);
    if (std::getenv("BM_STEP_COST"))
        for (const auto& [way, n] : after)
            if (!before.count(way) ? n > 1 : n != before.at(way)) std::printf("%s: %zu, then %zu\n", way.c_str(), before.count(way) ? before.at(way) : 0, n);
    INFO("beasts called ", f.spawns.size());
    for (const auto& [way, n] : after) {
        const auto was = before.find(way);
        if (was != before.end()) CHECK_MESSAGE(n < was->second + 15, "the table ", way, " had ", was->second, " entries, then ", n, ": ", keys[way]);
    }
    CHECK(after.size() < before.size() + 15);
}

// ---- orders (1.25): Stay, Guard here, Follow; inspect ----
namespace {
constexpr const char* kPostMark = "6d71f70d-602c-4d55-9de2-73e5b84133b5";
bool was_destroyed(const Fake& f, uint32_t entity) {
    return std::find(f.destroyed.begin(), f.destroyed.end(), entity) != f.destroyed.end();
}
void pick(BeastRig& b, uint32_t id, uint32_t target) {  // the game picks `target` for it
    auto& v = b.r.fake.components.at({ecs::SelectedTargets::kHash, id});
    reinterpret_cast<ecs::SelectedTargets*>(v.data())->targets[0].targetEntityId.id = target;
}
}  // namespace

TEST_CASE("beastmaster orders: Stay keeps the beast on its spot (it guards a mark there, no leash); Follow brings it along again") {
    BeastRig b;
    wolf_out(b);
    const std::string said = b.reply("beastmaster.stay");
    CHECK(said.find("Wolf stays here") != std::string::npos);
    REQUIRE(b.r.fake.spawns.size() == 2);  // the wolf, then the mark where the wolf stands
    CHECK(guid_text(b.r.fake.spawns[1].guid) == kPostMark);
    CHECK(std::abs(b.r.fake.spawns[1].x - b.r.fake.spawns[0].x) < 0.01);
    CHECK(b.guards().back() == std::make_pair(1234u, 1235u));
    b.seconds(1);
    CHECK(b.hud("out").find("Wolf (stays)") != std::string::npos);
    CHECK(b.reply("beastmaster.list").find("out, stays") != std::string::npos);

    place(b.r.fake, 1, 80, 10, 0);  // its owner walks 80 m off: beyond the leash, within post_far_m
    b.seconds(5);
    CHECK(teleports_of(b.r.fake, 1234) == 0);
    CHECK(b.guards().back() == std::make_pair(1234u, 1235u));  // never back to its owner
    CHECK(b.r.fake.spawns.size() == 2);                        // the same mark all along

    CHECK(b.reply("beastmaster.follow") == "Wolf follows you again.");
    CHECK(was_destroyed(b.r.fake, 1235));
    CHECK(b.guards().back() == std::make_pair(1234u, 1u));
    b.seconds(5);
    CHECK(teleports_of(b.r.fake, 1234) >= 1);  // the leash is back
    CHECK(b.hud("out").find("Wolf (out)") != std::string::npos);
    CHECK(b.reply("beastmaster.follow") == "Your beasts follow you already.");
}

TEST_CASE("beastmaster orders: a beast on a post goes home when its owner is more than 100 m from the spot, or when it is sent home") {
    BeastRig b;
    wolf_out(b);
    REQUIRE(b.reply("beastmaster.guard").find("guards this spot") != std::string::npos);
    place(b.r.fake, 1, 150, 10, 0);
    b.seconds(2);
    CHECK(b.noted("Wolf goes home: you left it more than 100 m behind"));
    CHECK(was_destroyed(b.r.fake, 1234));
    CHECK(was_destroyed(b.r.fake, 1235));  // its mark too
    CHECK(b.reply("beastmaster.list").find("at home") != std::string::npos);
    CHECK(b.reply("beastmaster.stay") == "No beast of yours is out: call one first.");
}

TEST_CASE("beastmaster orders: a beast on Guard goes at a monster within 15 m of its spot, in any mode, and drops one that leads 30 m away; Attack leaves it") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    const double x = b.r.fake.spawns[0].x, z = b.r.fake.spawns[0].z;
    REQUIRE(b.reply("beastmaster.mode passive").find("passive") != std::string::npos);
    REQUIRE(b.reply("beastmaster.guard").find("guards this spot") != std::string::npos);
    creature(b, 61, x, z + 25, kVukahFoe);  // too far from the spot
    b.seconds(2);
    CHECK(ordered(b, 1234) == 0u);
    creature(b, 60, x, z + 10, kVukahFoe);
    b.seconds(2);
    CHECK(ordered(b, 1234) == 60u);
    CHECK(held(b, 1234));
    b.look(1, 0, 10.5, 0, 0);
    CHECK(b.reply("beastmaster.attack").find("keep their spots") != std::string::npos);
    place(b.r.fake, 60, x, 10, z + 40);  // it runs: more than twice 15 m from the spot
    b.seconds(2);
    CHECK_FALSE(held(b, 1234));
    CHECK(ordered(b, 1234) == 0u);
}

TEST_CASE("beastmaster orders: a beast told to Stay fights nothing, but for 10 s what hit it") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    creature(b, 60, 3, 3, kVukahFoe);
    REQUIRE(b.reply("beastmaster.stay").find("stays here") != std::string::npos);
    pick(b, 1234, 60);  // the game's own senses pick the monster
    b.seconds(1);
    CHECK(ordered(b, 1234) == 0u);  // taken away
    deliver(b.r.fake, "HitEvent", hit_event(60, 1234));
    b.seconds(1);
    pick(b, 1234, 60);
    b.seconds(5);
    CHECK(ordered(b, 1234) == 60u);  // it fights back
    b.seconds(10);
    CHECK(ordered(b, 1234) == 0u);
}

TEST_CASE("beastmaster orders: the wheel has one entry for the orders, the next of Stay, Guard here and Follow") {
    BeastRig b;
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Stay") < 0);  // no beast out: no order
    wolf_out(b);
    b.seconds(1);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 2);
    const auto w = b.r.fake.wheels[1];
    const int stay = index_of(w.items, "Stay");
    REQUIRE(stay >= 0);
    w.cb(kClient, stay, w.user);
    b.seconds(1);
    CHECK(b.noted("Wolf stays here"));
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 3);
    CHECK(index_of(b.r.fake.wheels[2].items, "Guard here") >= 0);
    CHECK(index_of(b.r.fake.wheels[2].items, "Stay") < 0);
}

namespace {
// Player 1's camera at (0, 12, 0), looking north and `down` degrees down.
void look_down(BeastRig& b, double down) {
    auto& cam = component<ecs::PlayerInput>(b.r.fake, 1).fromClient.camera;  // all zero
    cam.position.y = 12ll << 32;
    auto& q = cam.orientation;
    q.x = static_cast<float>(std::sin(down * 3.14159265358979 / 360.0));
    q.w = static_cast<float>(std::cos(down * 3.14159265358979 / 360.0));
}
// The core's answer to the ground asked for last: `y`, or none.
void ground(BeastRig& b, double y, bool ok = true) {
    REQUIRE(!b.r.fake.ground_asks.empty());
    const auto ask = b.r.fake.ground_asks.back();
    EmfGround g{};
    g.size = sizeof g;
    g.status = ok ? EMF_GROUND_OK : EMF_GROUND_FAILED;
    g.x = ask.x;
    g.y = y;
    g.z = ask.z;
    g.why = "";
    ask.cb(ask.world, &g, ask.user);
}
}  // namespace

TEST_CASE("beastmaster go: a beast walks to the ground looked at and guards it; it is not teleported there") {
    BeastRig b;
    wolf_out(b);
    look_down(b, 5.71);  // 1 in 10: level with the player's feet (y 10) 20 m ahead
    CHECK(b.reply("beastmaster.go") == "Go!");
    REQUIRE(b.r.fake.ground_asks.size() == 1);
    CHECK(b.r.fake.ground_asks[0].z == doctest::Approx(20).epsilon(0.01));
    ground(b, 11);  // a slope: the crosshair meets y 11 at 10 m, so that spot is asked for
    REQUIRE(b.r.fake.ground_asks.size() == 2);
    CHECK(b.r.fake.ground_asks[1].z == doctest::Approx(10).epsilon(0.01));
    const size_t guards = b.guards().size();
    ground(b, 11);
    CHECK(b.noted("Wolf goes there and guards the spot."));
    CHECK(b.guards().size() > guards);
    place(b.r.fake, 1234, 0, 10, -45);  // far off: it walks
    const size_t put = teleports_of(b.r.fake, 1234);
    b.seconds(10);
    CHECK(teleports_of(b.r.fake, 1234) == put);
    CHECK(b.guards().size() > guards + 1);  // told again on the way
    b.seconds(15);
    CHECK(teleports_of(b.r.fake, 1234) > put);  // it did not get there in its 20 s
}

TEST_CASE("beastmaster go: not to the sky, too far off, where no ground is, or with no beast out") {
    BeastRig b;
    look_down(b, 5.71);
    CHECK(b.reply("beastmaster.go") == "No beast of yours is out: call one first.");
    wolf_out(b);
    look_down(b, -10);
    CHECK(says(b.reply("beastmaster.go"), "Look at the ground"));
    look_down(b, 2);  // level ground 57 m away
    CHECK(says(b.reply("beastmaster.go"), "Look at the ground"));
    CHECK(b.r.fake.ground_asks.empty());
    look_down(b, 5.71);
    b.reply("beastmaster.go");
    ground(b, 0, false);
    CHECK(b.noted("They cannot go there."));
    b.r.fake.ground_ok = false;
    CHECK(b.reply("beastmaster.go") == "They cannot go there.");
}

TEST_CASE("beastmaster inspect: a wild wolf can be tamed and takes its bait; your own beast says what it does; other creatures cannot be tamed") {
    BeastRig b;
    CHECK(b.reply("beastmaster.inspect") == "Look at a creature (within 40 m) to inspect it.");
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 6, kWildBeast, 50, 100);
    const std::string wild = b.reply("beastmaster.inspect");
    CHECK(wild.find("Wolf: can be tamed") != std::string::npos);
    CHECK(wild.find("Feed it Lean Meat (3 times)") != std::string::npos);
    CHECK(wild.find("Beat it below 25 % health") != std::string::npos);
    CHECK(wild.find("Health 50 %") != std::string::npos);
CHECK_FALSE(game_bindings::is_game_key(game_bindings::manifest_default("mods/beastmaster/mod.json", "inspect_key")));
        press(b, VK_HOME);  // the inspect key (Home: the game, Kiln (Insert is its menu) and the other mods leave it free) says the same on screen
    CHECK(b.noted("Wolf: can be tamed"));

    place(b.r.fake, 50, 0, 10, -30);  // behind the player now
    creature(b, 61, 0, 6, kVukahFoe);
    CHECK(b.reply("beastmaster.inspect").find("This creature cannot be tamed") != std::string::npos);
    place(b.r.fake, 61, 0, 10, -30);

    wolf_out(b);
    place(b.r.fake, 1234, 0, 10, 6);
    CHECK(b.reply("beastmaster.inspect").find("Wolf: your wolf, loyalty 1, follows you") != std::string::npos);
    REQUIRE(b.reply("beastmaster.stay").find("Wolf stays here") != std::string::npos);  // the one looked at
    CHECK(b.reply("beastmaster.inspect").find("stays here") != std::string::npos);
}

// ---- the Beasts window drawn by Beastmaster Window (a C# mod on Kiln), over emf.libraries ----
namespace {
// Beastmaster with a stand-in for Kiln's bridge to C# mods: ui.show calls are kept (answered by `kiln answer`, or
// refused as when the C# mod is not there), ui.action is told by `kiln act`.
struct KilnRig : BeastRig {
    KilnRig() {
        edit_main("local wild_mod = require(\"wild\")\n",
                  "KILN = { n = 0, absent = false }\n"
                  "emf.libraries = {\n"
                  "  subscribe = function(name, v, fn, side) KILN.sub = name .. ' ' .. v .. ' ' .. side; KILN.fn = fn; return 1 end,\n"
                  "  call = function(world, name, v, value, cb)\n"
                  "    if KILN.absent then return nil, 'unavailable' end\n"
                  "    KILN.n = KILN.n + 1; KILN.name = name; KILN.last = value; KILN.cb = cb\n"
                  "    return true\n"
                  "  end,\n"
                  "}\n"
                  "emf.command(\"kiln\", \"test\", function(w, a)\n"
                  "  if a[1] == 'absent' then KILN.absent = true\n"
                  "  elseif a[1] == 'answer' then KILN.cb(w, a[2] == 'ok' and { ok = true } or { ok = false, error = 'no ui' })\n"
                  "  elseif a[1] == 'act' then KILN.fn(w, { opening = tonumber(a[2]), kind = a[3], key = a[4], text = a[4] })\n"
                  "  else\n"
                  "    local m = KILN.last and KILN.last.model\n"
                  "    local rows = {}\n"
                  "    for _, r in ipairs(m and m.rows or {}) do\n"
                  "      rows[#rows + 1] = (r.key or '-') .. '=' .. r.title .. (r.sel and '*' or '') .. (r.pic and ('@' .. r.pic) or '') .. (r.badge and ('!' .. r.badge) or '')\n"
                  "    end\n"
                  "    local acts = {}\n"
                  "    for _, x in ipairs(m and m.actions or {}) do acts[#acts + 1] = x.key .. (x.off and '-' or '+') end\n"
                  "    emf.reply(string.format('%s|n %d|%s|opening %s|%s|%s|card %s|%s|note %s', tostring(KILN.sub), KILN.n, tostring(KILN.name),\n"
                  "      tostring(KILN.last and KILN.last.opening), tostring(m and m.counter), table.concat(rows, ','), tostring(m and m.card and m.card.name),\n"
                  "      table.concat(acts, ','), tostring(m and m.note)))\n"
                  "  end\n"
                  "end)\n");
    }
    std::string kiln(const std::string& what = "state") { return reply("beastmaster.kiln " + what); }
};
bool kiln_has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
}  // namespace

TEST_CASE("kiln window: with Beastmaster Window there, E at a stable sends it the window's model and EMF's own window stays shut") {
    KilnRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    CHECK(b.r.fake.windows.empty());
    const std::string s = b.kiln();
    CAPTURE(s);
    CHECK(kiln_has(s, "beastmaster-window:ui.action 1 server|n 1|beastmaster-window:ui.show|opening 1|"));
    CHECK(kiln_has(s, "|Active 1/2, stable 2/8|active.1=Fang@beastmaster.wolf!Active,-=Empty slot!Active,-=Locked slot,beast.Tusk="));
    CHECK(kiln_has(s, "beast.Tusk=Tusk@beastmaster.boar,beast.Rex=Rex@beastmaster.hound|card nil|make_active-,store-,release-"));
    b.kiln("answer ok");
    CHECK(b.r.fake.windows.empty());
}

TEST_CASE("kiln window: its clicks select, store and rename a beast; closed lets E open it again") {
    KilnRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    b.kiln("answer ok");
    b.kiln("act 1 click beast.Tusk");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    std::string s = b.kiln();
    CAPTURE(s);
    CHECK(kiln_has(s, "|n 2|"));
    CHECK(kiln_has(s, "beast.Tusk=Tusk*@beastmaster.boar"));
    CHECK(kiln_has(s, "|card Tusk|make_active+,store-,release+"));
    b.kiln("act 1 click make_active");
    s = b.kiln();
    CHECK(kiln_has(s, "active.2=Tusk*@beastmaster.boar!Active"));
    CHECK(kiln_has(s, "make_active-,store+"));
    b.kiln("act 1 rename Gore");
    s = b.kiln();
    CHECK(kiln_has(s, "active.2=Gore*"));
    CHECK(kiln_has(s, "|card Gore|"));
    CHECK(kiln_has(s, "note Tusk is now called Gore."));
    b.kiln("act 1 rename Fang");  // taken
    CHECK(kiln_has(b.kiln(), "note The name Fang is taken."));
    b.kiln("act 7 click store");  // another opening's click: not ours
    CHECK(kiln_has(b.kiln(), "make_active-,store+"));
    b.kiln("act 1 closed");
    press(b, kE);
    CHECK(kiln_has(b.kiln(), "|opening 2|"));
    CHECK(b.r.fake.windows.empty());
}

TEST_CASE("kiln window: without Beastmaster Window, and when it cannot show the window, EMF's own window opens") {
    SUBCASE("the C# mod is not there") {
        KilnRig b;
        three_beasts(b);
        at_stable(b);
        b.kiln("absent");
        press(b, kE);
        REQUIRE(b.r.fake.windows.size() == 1u);
        CHECK(b.r.fake.windows.back().title == "Beasts");
        click(b, "beast.Tusk");
        CHECK(shows(shown(b), "Boar, level 10"));
    }
    SUBCASE("it answers that it cannot") {
        KilnRig b;
        three_beasts(b);
        at_stable(b);
        press(b, kE);
        CHECK(b.r.fake.windows.empty());
        b.kiln("answer no");
        REQUIRE(b.r.fake.windows.size() == 1u);
        click(b, "beast.Tusk");
        CHECK(shows(shown(b), "Boar, level 10"));
        click(b, "", EMF_UI_CLOSED);
        press(b, kE);  // not asked again: the plain window at once
        CHECK(b.r.fake.windows.size() == 2u);
        CHECK(kiln_has(b.kiln(), "|n 1|"));
    }
}

// ---- the Beasts window through the loader's own game look (emf.window with look = "game", game_screen.lua) ----
namespace {
// A stand-in for a host with Lua 1.45's windows: emf.window_looks, and emf.window / emf.window_update that keep the
// definition (this repository's host would refuse the new row fields). "beastmaster.look": what was last shown;
// "beastmaster.look ev <kind> <key or text>": an event from the window; "beastmaster.look hide": the look is known but
// not drawn (the loader's drawing is off).
struct LookRig : BeastRig {
    explicit LookRig(bool net = false, const std::map<std::string, std::string>& settings = {}) : BeastRig(settings, net) {
        edit_main("local wild_mod = require(\"wild\")\n",
                  "LOOK = { n = 0, shown = true }\n"
                  "LOOK.refused = ''\n"
                  "local MOST = { text = 256, heading = 256, bar = 256, subtitle = 256, trailing = 256, tooltip = 512, badge = 48, hint = 64,\n"
                  "  button = 48, row = 48, slot = 48, input = 48 }\n"
                  "local function refused(def)  -- as Kiln's v26_model.cpp\n"
                  "  local why\n"
                  "  if #def.title > 64 or #(def.counter or '') > 64 then why = 'title or counter' end\n"
                  "  for _, t in ipairs({ def.rows, def.detail or {}, def.actions or {} }) do\n"
                  "    if #t > (t == def.actions and 16 or 256) then why = 'too many rows' end\n"
                  "    for i, r in ipairs(t) do\n"
                  "      for k, most in pairs(MOST) do if #(r[k] or '') > most then why = i .. ': ' .. k .. ' over ' .. most .. ': ' .. r[k] end end\n"
                  "    end\n"
                  "  end\n"
                  "  LOOK.refused = why or LOOK.refused\n"
                  "  return why ~= nil\n"
                  "end\n"
                  "emf.window_looks = function() return { game = true }, LOOK.shown end\n"
                  "local real_window = emf.window\n"
                  "emf.window = function(id, def, fn)\n"
                  "  if def.look ~= 'game' then return real_window(id, def, fn) end\n"
                  "  if refused(def) then return false end\n"
                  "  LOOK.n = LOOK.n + 1; LOOK.id = id; LOOK.def = def; LOOK.fn = fn; LOOK.open = true\n"
                  "  return true\n"
                  "end\n"
                  "local real_update = emf.window_update\n"
                  "emf.window_update = function(id, def)\n"
                  "  if def.look ~= 'game' then return real_update(id, def) end\n"
                  "  if not LOOK.open or refused(def) then return false end\n"
                  "  LOOK.n = LOOK.n + 1; LOOK.def = def\n"
                  "  return true\n"
                  "end\n"
                  "emf.command(\"look\", \"test\", function(w, a)\n"
                  "  if a[1] == 'hide' then LOOK.shown = false\n"
                  "  elseif a[1] == 'refused' then emf.reply('refused ' .. LOOK.refused .. (LOOK.open and '' or ' not open'))\n"
                  "  elseif a[1] == 'ev' then\n"
                  "    if a[2] == 'closed' then LOOK.open = false end\n"
                  "    LOOK.fn(w, { kind = a[2], key = a[2] == 'input' and 'name' or a[3], text = a[3], reason = 'player' })\n"
                  "  else\n"
                  "    local d = LOOK.def or { rows = {}, detail = {}, actions = {} }\n"
                  "    if a[1] == 'end' then  -- the card's last rows and the actions (the whole card is too long for one reply)\n"
                  "      local last = {}\n"
                  "      for i = math.max(1, #d.detail - 3), #d.detail do last[#last + 1] = d.detail[i] end\n"
                  "      d = { rows = {}, detail = last, actions = d.actions }\n"
                  "    end\n"
                  "    local function list(t)\n"
                  "      local out = {}\n"
                  "      for _, r in ipairs(t) do\n"
                  "        out[#out + 1] = (r.row or r.button or r.input or r.heading and 'H' or r.bar and 'B' or r.separator and 'S' or '-') .. '=' ..\n"
                  "          tostring(r.heading or r.text or '') .. (r.selected and '*' or '') .. (r.disabled and '~' or '') .. (r.badge and ('!' .. r.badge) or '') ..\n"
                  "          (r.count and (' x' .. r.count) or '') ..\n"
                  "          (r.same_line and '>' or '')\n"
                  "      end\n"
                  "      return table.concat(out, ',')\n"
                  "    end\n"
                  "    emf.reply(string.format('n %d|%s|%s|%s|%s|rows %s|detail %s|actions %s', LOOK.n, tostring(LOOK.id), tostring(d.look), tostring(d.world),\n"
                  "      tostring(d.counter), list(d.rows), list(d.detail), list(d.actions)))\n"
                  "  end\n"
                  "end)\n");
    }
    std::string look(const std::string& what = "state") { return reply("beastmaster.look " + what); }
};
}  // namespace

TEST_CASE("game look: on a host that draws it, E at a stable opens the Beasts window with look = game: list, card and actions") {
    LookRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(b.r.fake.windows.empty());  // not the plain window
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "n 1|stable|game|server|Active 1/2, stable 2/8|rows active.1=Fang!Active,-=Empty slot~!Active,-=Locked slot~,beast.Tusk=Tusk,beast.Rex=Rex,tab.journal=Journal,tab.guide=Guide|"));
    CHECK(kiln_has(s, "|detail H=Beasts,-=Select a beast in the list.|actions make_active=Make active~,"));
    b.look("ev click beast.Tusk");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "n 2|"));
    CHECK(kiln_has(s, "beast.Tusk=Tusk*"));
    CHECK(kiln_has(s, "|detail H=Tusk,B=,-=Loyalty,-=Strength,-=Monsters,-=State,-=Deeds,own_mode=Mode: as the others (defending),job=Brings meat and hides>,share=Shared: no,S=Talents,"));
    CHECK(kiln_has(s, "S=Talents,-=Strength 0/5,talent.strength=+~>,-=Toughness 0/5,"));
    s = b.look("end");
    CAPTURE(s);
    CHECK(kiln_has(s, "reset_talents=Reset talents~,S=Name,name=Tusk|actions make_active=Make active,"));
}

TEST_CASE("1.37.0: in the game's look no row of a beast carries a count") {
    LookRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    const std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "active.1=Fang!Active,"));
    CHECK(!kiln_has(s, " x1"));
}

TEST_CASE("first pack beast: the window in the game's look has the row and the button too") {
    LookRig b;
    three_beasts(b);
    carries(b, 1, kLlamaHarness);
    at_stable(b);
    press(b, kE);
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "-=Pack llama~!Pack beast,beast.Tusk=Tusk"));
    CHECK(kiln_has(s, "pack=Pack beast: Call,"));
    b.look("ev click pack");
    REQUIRE(b.r.fake.takes.size() == 1u);
    CHECK(b.r.fake.takes[0].item == kLlamaHarness);
}

TEST_CASE("game look: the journal is a row of the list; its page has a line for each family") {
    LookRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    CHECK(kiln_has(b.look(), "beast.Rex=Rex,tab.journal=Journal,tab.guide=Guide|"));
    b.look("ev click tab.journal");
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "tab.journal=Journal*,tab.guide=Guide|"));
    CHECK(kiln_has(s, "|detail H=Journal,S=Milestones,-=Beast Friend,-=Alpha Tamer,"));
    CHECK(kiln_has(s, "-=Beastmaster,S=Kinds,-=Wolf,-=Boar,"));
    CHECK(!kiln_has(s, "Talents"));
    CHECK(kiln_has(s, "actions make_active=Make active~,"));
    b.look("ev click beast.Tusk");
    CHECK(kiln_has(b.look(), "|detail H=Tusk,"));
}

TEST_CASE("game look: the name box renames the selected beast; closed lets E open it again") {
    LookRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    b.look("ev click beast.Tusk");
    b.look("ev input Tusker");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "beast.Tusker=Tusker*"));
    CHECK(kiln_has(s, "|detail H=Tusker,-="));  // the note stands under the heading, not at the end of a scrolling card
    CHECK_FALSE(kiln_has(s, "|detail H=Tusker,-=Loyalty"));
    CHECK(kiln_has(b.look("end"), "S=Name,name=Tusker|actions"));
    b.look("ev closed");
    press(b, kE);
    s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "n 4|"));
    CHECK(b.r.fake.windows.empty());
}

TEST_CASE("game look: where the look is known but not drawn, the plain window opens as before") {
    LookRig b;
    three_beasts(b);
    at_stable(b);
    b.look("hide");
    press(b, kE);
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(b.r.fake.windows.back().id == "beastmaster.stable");
    CHECK(kiln_has(b.look(), "n 0|"));
}

TEST_CASE("game look: a joined player whose game draws it gets the window's model; their click and new name act on the server") {
    LookRig b(true);
    b.r.fake.net_peer_version = 1;
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    joined_at_stable(b);
    REQUIRE(sent_to(b, 2).size() == 1u);
    const std::string win = sent_to(b, 2)[0];
    CHECK(kiln_has(win, "\"model\":"));
    CHECK(kiln_has(win, "\"rows\":"));  // for a game whose drawing is off just then
    relay_down(b, 2);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(b.r.fake.windows.empty());
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "n 1|stable|game|client|"));
    CHECK(kiln_has(s, "beast.Tusk=Tusk"));
    b.look("ev click beast.Tusk");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    CHECK(kiln_has(b.look(), "beast.Tusk=Tusk*"));
    b.look("ev input Tusker");
    REQUIRE(sent_up(b).size() == 1u);
    CHECK(kiln_has(sent_up(b)[0], "\"t\":\"rename\""));
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(kiln_has(b.look(), "beast.Tusker=Tusker*"));
}

TEST_CASE("game look: a joined player's game without it, or with its drawing off, gets the plain window") {
    {
        BeastRig b({}, true);
        joined_at_stable(b);
        REQUIRE(sent_to(b, 2).size() == 1u);
        CHECK_FALSE(kiln_has(sent_to(b, 2)[0], "\"model\":"));
    }
    LookRig b(true);
    b.r.fake.net_peer_version = 1;
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    joined_at_stable(b);
    b.look("hide");
    relay_down(b, 2);
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(kiln_has(b.look(), "n 0|"));
}

TEST_CASE("game look: a joined player's game lays out no model it does not understand and counts the rests down itself") {
    LookRig b(true);
    b.r.fake.net_peer_version = 1;
    from_server(b, R"({"t":"win","n":1,"open":true,"title":"Beasts","rows":[{"text":"x"}],"model":{"title":"Beasts","rows":7}})");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    REQUIRE(b.r.fake.windows.size() == 1u);  // the rows
    CHECK(kiln_has(b.look(), "n 0|"));
}

// ---- nature and quirks (nature.lua) ----
namespace {
const std::map<std::string, std::string> kNatures = {{"natures", "1"}, {"beast_health", "100"}, {"beast_damage", "100"}};
double damage_of(BeastRig& b, uint32_t id) { return now_of<ecs::DamageMod>(b, id).dataStorage[2]; }
void wolf_out(BeastRig& b, const std::string& nature) {
    b.reply("beastmaster.give wolf");
    const std::string said = b.reply("beastmaster.nature Wolf " + nature);
    REQUIRE_MESSAGE(says(said, "Wolf is "), said);
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}
}  // namespace

TEST_CASE("nature: up and down 10 % of health, damage and speed on a beast out, on top of its role; off, they count for nothing") {
    BeastRig b(kNatures);
    component<ecs::Movement>(b.r.fake, 1234).dataStorage[1] = 1;
    wolf_out(b, "fierce");
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15 * 1.1));
    CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 8);  // 100 x 1.2 x 0.9 - 100
    b.reply("beastmaster.nature Wolf swift");
    one_step(b);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15));
    CHECK(speed_of(b, 1234) == doctest::Approx(1.1));
    b.reply("beastmaster.nature Wolf calm");
    one_step(b);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15));
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    b.reply("beastmaster.nature Wolf reckless");
    b.r.fake.settings["beastmaster.natures"] = "false";
    for (auto& [mod, cb] : b.r.fake.setting_watchers)
        if (mod == "beastmaster") cb.first(kServer, "beastmaster", "natures", cb.second);
    b.seconds(1);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15));
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    CHECK_FALSE(says(b.reply("beastmaster.talents Wolf"), "Reckless"));
    CHECK(says(b.saved(), "n 0x00000000000000aa reckless - 0 Wolf"));  // kept
}

namespace {
// ClientLocomotion's runSpeed, from which on the game plays the run (not the walk) on this creature
float& run_from(BeastRig& b, uint32_t id) { return live_of<ecs::ClientLocomotion>(b, id).runSpeed; }
void with_run(BeastRig& b, uint32_t id, float from = 5.8f) {
    component<ecs::Movement>(b.r.fake, id).dataStorage[1] = 1;
    component<ecs::ClientLocomotion>(b.r.fake, id).runSpeed = from;
}
}  // namespace

TEST_CASE("nature: a slow beast (Reckless, Stubborn) runs from a lower speed on, so it does not walk at a run's speed; one that is not keeps the game's") {
    BeastRig b(kNatures);
    with_run(b, 1234);
    wolf_out(b, "reckless");
    CHECK(speed_of(b, 1234) == doctest::Approx(0.9));
    CHECK(run_from(b, 1234) == doctest::Approx(5.22));
    b.seconds(2);
    CHECK(run_from(b, 1234) == doctest::Approx(5.22));  // not again on top of itself
    run_from(b, 1234) = 5.0f;  // the game writes it anew
    b.seconds(1);
    CHECK(run_from(b, 1234) == doctest::Approx(4.5));
    b.reply("beastmaster.nature Wolf swift");
    one_step(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.1));
    CHECK(run_from(b, 1234) == doctest::Approx(5.0));  // a faster one runs as early as before
    b.reply("beastmaster.nature Wolf stubborn");
    one_step(b);
    CHECK(run_from(b, 1234) == doctest::Approx(4.5));
    b.reply("beastmaster.nature Wolf calm");
    one_step(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    CHECK(run_from(b, 1234) == doctest::Approx(5.0));
}

TEST_CASE("nature: a slow beast that is no longer ours gets the game's run back, unless the game changed it meanwhile") {
    for (const bool changed : {false, true}) {
        CAPTURE(changed);
        BeastRig b(kNatures);
        with_run(b, 1234);
        wolf_out(b, "stubborn");
        REQUIRE(run_from(b, 1234) == doctest::Approx(5.22));
        component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
        if (changed) run_from(b, 1234) = 3.0f;
        b.seconds(2);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
        CHECK(run_from(b, 1234) == doctest::Approx(changed ? 3.0 : 5.8));
    }
}

TEST_CASE("nature: a game version whose ClientLocomotion is another: the slow beast is slow all the same, one line in the log") {
    BeastRig b(kNatures);
    with_run(b, 1234);
    const std::pair<uint32_t, uint32_t> key{ecs::ClientLocomotion::kHash, 1234};
    b.r.fake.components[key].resize(ecs::ClientLocomotion::kSize - 4);
    const auto before = b.r.fake.components[key];
    wolf_out(b, "reckless");
    b.seconds(3);
    CHECK(speed_of(b, 1234) == doctest::Approx(0.9));
    CHECK(b.r.fake.components[key] == before);
    CHECK(logged(b.r.fake, "ClientLocomotion") == 1);
    b.reply("beastmaster.nature Wolf calm");
    b.seconds(1);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    CHECK(logged(b.r.fake, "ClientLocomotion") == 1);
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("nature: the run is set on the server world only: the host sets it for a joined player's beast, a joined player's own game nothing") {
    BeastRig b(kNatures, true);
    write(b.data, "b 0x00000000000000bb wolf 0 0 Grey\na 0x00000000000000bb Grey\nn 0x00000000000000bb reckless - 0 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    with_run(b, 1234);
    next_beast(b, 1234);
    const std::string said = b.reply("beastmaster.call Grey", 2, 0xBB);
    REQUIRE_MESSAGE(says(said, "comes"), said);
    b.seconds(1);
    CHECK(run_from(b, 1234) == doctest::Approx(5.22));
    run_from(b, 1234) = 5.8f;  // as a joined game's own copy might have it
    client_steps(b, 200);
    CHECK(run_from(b, 1234) == 5.8f);
}

// ---- 1.37.0: a slow beast catches up ----
namespace {
constexpr uint8_t kGuardState = 20, kIdleState = 2, kStrollState = 15, kCombatState = 6;
// A snake's Movement (run 4.5 m/s) on the beast that is out; it follows player 1, from `m` metres away.
void slow_kind(BeastRig& b, uint32_t id, float run = 4.5f) {
    auto& m = component<ecs::Movement>(b.r.fake, id);
    m.dataStorage[1] = 1;
    m.dataStorage[4] = run;
    component<ecs::ClientLocomotion>(b.r.fake, id).runSpeed = run * 0.967f;
}
void follows_from(BeastRig& b, uint32_t id, double m, uint8_t state = kGuardState) {
    auto& ai = component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, id);
    ai.guardEntityId.id = 1;
    ai.state = static_cast<emf::gen::enemy01::State>(state);
    place(b.r.fake, id, 0, 10, m);
}
void slow_out(BeastRig& b, const std::string& nature = "calm", float run = 4.5f) {
    slow_kind(b, 1234, run);
    wolf_out(b, nature);
    follows_from(b, 1234, 5);
    b.seconds(1);
}
const double kCatch = 6.0 / 4.5;
}  // namespace

TEST_CASE("catch up: a slow beast that follows runs at 6 m/s from 12 m on until it is within 8 m, its run's limit as it was") {
    BeastRig b(kNatures);
    slow_out(b);
    follows_from(b, 1234, 11);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    follows_from(b, 1234, 13);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
    CHECK(run_from(b, 1234) == doctest::Approx(4.5 * 0.967));
    b.seconds(3);
    CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));  // not again on top of itself
    follows_from(b, 1234, 9);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
    follows_from(b, 1234, 7);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    follows_from(b, 1234, 9);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("catch up: a beast that runs 6 m/s or more has nothing to catch up with") {
    for (const float run : {6.0f, 7.5f}) {
        CAPTURE(run);
        BeastRig b(kNatures);
        slow_out(b, "calm", run);
        follows_from(b, 1234, 30);
        b.seconds(1);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    }
}

TEST_CASE("catch up: with a nature, Swiftness and a speed the game changes it is still 6 m/s, and the run's limit is the nature's") {
    BeastRig b(kNatures);
    slow_out(b, "reckless");  // 0.9
    REQUIRE(speed_of(b, 1234) == doctest::Approx(0.9));
    follows_from(b, 1234, 20);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
    CHECK(run_from(b, 1234) == doctest::Approx(4.5 * 0.967 * 0.9));
    live_of<ecs::Movement>(b, 1234).dataStorage[1] -= 0.2f;  // the game slows it
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
    follows_from(b, 1234, 5);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(0.8 * 0.9));
    live_of<ecs::Movement>(b, 1234).dataStorage[1] += 0.2f;  // and gives it back
    b.reply("beastmaster.nature Wolf swift");  // 1.1
    follows_from(b, 1234, 20);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
    CHECK(run_from(b, 1234) == doctest::Approx(4.5 * 0.967));
    follows_from(b, 1234, 5);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.1));
}

TEST_CASE("catch up: never more than twice the game's speed, and a beast held still (speed 0) stays held") {
    BeastRig b(kNatures);
    slow_out(b, "calm", 1.0f);
    follows_from(b, 1234, 20);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(2.0));
    live_of<ecs::Movement>(b, 1234).dataStorage[1] = 0.0f;
    a_tenth(b);
    CHECK(speed_of(b, 1234) == 0.0f);
}

TEST_CASE("catch up: only while the game has it follow its owner: not in a fight, standing, on a stroll, or guarding something else") {
    BeastRig b(kNatures);
    slow_out(b);
    for (const uint8_t state : {kCombatState, kIdleState, kStrollState}) {
        CAPTURE(state);
        follows_from(b, 1234, 20);
        a_tenth(b);
        REQUIRE(speed_of(b, 1234) == doctest::Approx(kCatch));
        follows_from(b, 1234, 20, state);
        a_tenth(b);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    }
    follows_from(b, 1234, 20);
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 999;  // another mod's waypoint
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("catch up: not on Stay or Guard, nor while an order sends it at a foe") {
    BeastRig b(kNatures);
    slow_out(b);
    follows_from(b, 1234, 20);
    a_tenth(b);
    REQUIRE(speed_of(b, 1234) == doctest::Approx(kCatch));
    SUBCASE("stay") { b.reply("beastmaster.stay Wolf"); }
    SUBCASE("guard") { b.reply("beastmaster.guard Wolf"); }
    SUBCASE("attack") {
        creature(b, 70, 0, 6, kSkeletonFoe);
        b.look(1, 0, 11, 0, 0);
        b.reply("beastmaster.attack");
    }
    follows_from(b, 1234, 20);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("catch up: nothing of it stays on a creature that is no longer ours or was sent home") {
    for (const bool sent_home : {false, true}) {
        CAPTURE(sent_home);
        BeastRig b(kNatures);
        slow_out(b);
        follows_from(b, 1234, 20);
        a_tenth(b);
        REQUIRE(speed_of(b, 1234) == doctest::Approx(kCatch));
        component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
        if (sent_home) b.reply("beastmaster.dismiss Wolf");  // before any step: it is left alive
        REQUIRE_FALSE(contains(b.r.fake.destroyed, 1234));
        b.seconds(2);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
        CHECK(run_from(b, 1234) == doctest::Approx(4.5 * 0.967));
        CHECK(b.host->status(b.id) == "running");
    }
}

TEST_CASE("nature: Night-eyed is stronger at night, Hunter while it goes for a wild animal") {
    BeastRig b(kNatures);
    set_daytime(b.r.fake, 12.0);
    wolf_out(b, "calm night-eyed hunter");
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15));
    set_daytime(b.r.fake, 20.0);
    b.seconds(2);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15 * 1.1));
    set_daytime(b.r.fake, 12.0);
    b.beast(700, kWolfGraph, 12, 0, kWildBeast, 50, 50);
    component<ecs::SelectedTargets>(b.r.fake, 1234).targets[0].targetEntityId.id = 700;
    b.seconds(2);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15 * 1.1));
    component<ecs::SelectedTargets>(b.r.fake, 1234).targets[0].targetEntityId.id = 0;
    b.seconds(2);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.15));
}

TEST_CASE("nature: quirks are on the beast's tab; Brave and Timid change the monsters it draws") {
    BeastRig b(kNatures);
    three_beasts(b);
    at_stable(b);
    b.reply("beastmaster.nature Fang calm brave hardy");
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Draws 30 % of the monsters in a fight"));
    CHECK(shows(shown(b), "Brave: draws 10 % more of the monsters"));
    CHECK(shows(shown(b), "Hardy: rests 25 % shorter after a fall"));
    b.reply("beastmaster.nature Fang calm timid glutton");
    b.seconds(2);
    CHECK(shows(shown(b), "Draws 10 % of the monsters in a fight"));
}

TEST_CASE("nature: Hardy rests 45 s of 60, Glutton 75 s") {
    for (const auto& [quirk, left] : {std::pair{"hardy", "comes back in 0:4"}, std::pair{"glutton", "comes back in 1:1"}}) {
        BeastRig b(kNatures);
        wolf_out(b, std::string("calm ") + quirk);
        deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
        b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
        b.seconds(2);
        CHECK_MESSAGE(b.noted(std::string("Wolf fell; it ") + left), quirk);
    }
}

TEST_CASE("nature: a Quick learner's eighth loyalty point brings one more; others' does not") {
    for (const auto& [quirk, points] : {std::pair{"quick-learner", "9"}, std::pair{"brave", "8"}}) {
        BeastRig b(kNatures);
        wolf_out(b, std::string("calm ") + quirk);
        for (uint32_t i = 0; i < 8; ++i) {
            creature(b, 100 + i, 0, 10, kSkeletonFoe);
            deliver(b.r.fake, "HitEvent", hit_event(1234, 100 + i));
            deliver(b.r.fake, "EntityDiedEvent", died_event(100 + i));
            b.seconds(1);
        }
        CHECK_MESSAGE(says(b.saved(), std::string("y 0x00000000000000aa ") + points + " Wolf"), quirk);
    }
}

TEST_CASE("nature: a Lazy beast trains 15 % slower") {
    BeastRig b(kNatures);
    three_beasts(b);
    b.reply("beastmaster.nature Fang calm lazy");
    training_grounds(b, 960, 10, 0);
    b.seconds(32);
    set_daytime(b.r.fake, 6.0);
    REQUIRE(says(b.reply("beastmaster.train Fang"), "goes to the Training Grounds"));
    b.seconds(2);
    set_daytime(b.r.fake, 14.0);  // 8 game hours: 0.85 of a point
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.train"), "(loyalty 1, 85 % of a point)"));
}

TEST_CASE("nature: a tamed beast's message says its nature, and it is saved") {
    BeastRig b(kNatures);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    b.reply("beastmaster.tame");
    b.seconds(4);
    CHECK(b.noted("You tamed a wolf: Wolf. It is "));
    CHECK(std::regex_search(b.saved(), std::regex("n 0x00000000000000aa [a-z]+ [a-z_,-]+ 0 Wolf")));
}

TEST_CASE("nature: a save from before gets natures once, its player is told once; a rename keeps them; the next load changes nothing") {
    BeastRig b(kNatures);
    write(b.data, "b 0x00000000000000aa wolf 0 0 Old Fang\nb 0x00000000000000aa boar 0 0 Tusk\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(13);  // after the welcome
    CHECK(b.noted("Your 2 beasts have a nature now: see it on its card at a stable."));
    std::smatch m;
    std::string saved = b.saved();
    CAPTURE(saved);
    REQUIRE(std::regex_search(saved, m, std::regex("n 0x00000000000000aa ([a-z]+ [a-z_,-]+ 0) Old Fang")));
    const std::string was = m[1];
    b.r.fake.notes.clear();
    b.r.fake.session = 3;
    fire_load(1);
    b.seconds(3);
    CHECK_FALSE(b.noted("nature now"));
    at_stable(b);
    b.reply("beastmaster.rename 1 Grey One");
    b.seconds(1);
    CHECK(says(b.saved(), "n 0x00000000000000aa " + was + " "));
    CHECK_FALSE(says(b.saved(), "Old Fang"));
}

TEST_CASE("nature: an unknown quirk is skipped, a beast with an unknown nature gets a new one, a pack beast none") {
    BeastRig b(kNatures);
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\nb 0x00000000000000aa packllama 0 0 Llama\n"
                  "n 0x00000000000000aa sturdy shiny,brave 0 Fang\nn 0x00000000000000aa dreamy - 0 Tusk\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(3);
    const std::string saved = b.saved();
    CAPTURE(saved);
    CHECK(says(saved, "n 0x00000000000000aa sturdy brave 0 Fang"));
    CHECK(says(saved, " Tusk"));
    CHECK_FALSE(says(saved, "dreamy"));
    CHECK(std::regex_search(saved, std::regex("n 0x00000000000000aa [a-z]+ [a-z_,-]+ 0 Tusk")));
    CHECK_FALSE(std::regex_search(saved, std::regex("n 0x00000000000000aa .* Llama")));
}

TEST_CASE("nature: Retrain asks twice, costs a loyalty, gives another nature, keeps the quirks, once a day; not at loyalty 1") {
    BeastRig b(kNatures);
    three_beasts(b);
    at_stable(b);
    b.reply("beastmaster.nature Fang fierce brave");
    b.reply("beastmaster.loyalty Fang 1");
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(off(shown(b), "retrain"));
    b.reply("beastmaster.loyalty Fang 3");
    b.seconds(2);
    CHECK_FALSE(off(shown(b), "retrain"));
    click(b, "retrain");
    CHECK(shows(shown(b), "Click Retrain again within 5 s: Fang gets a new nature and goes back to loyalty 2."));
    CHECK(shows(shown(b), "Fierce: +10 % damage, -10 % health"));
    click(b, "release");  // its first click: not the second of Retrain
    CHECK(shows(shown(b), "Click Release again within 5 s to let Fang go for good."));
    click(b, "retrain");
    CHECK(shows(shown(b), "Click Retrain again"));
    click(b, "retrain");
    CHECK(shows(shown(b), "Fang is at loyalty 2 now."));
    CHECK_FALSE(shows(shown(b), "Fierce:"));
    CHECK(shows(shown(b), "Brave:"));
    CHECK(off(shown(b), "retrain"));  // once a day
    CHECK(says(b.reply("beastmaster.retrain Fang"), "Fang was retrained lately: again in 24 h."));
}

TEST_CASE("nature: a beast given gets one; its odds: all nine natures, 60 / 32 / 8 % with 0 / 1 / 2 quirks, never two about the same") {
    BeastRig b(kNatures);
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"odds\", \"test\", function()\n"
                "  local nature = require('nature')\n"
                "  local seen, natures, n, bad, good, clash = {}, 0, { 0, 0, 0 }, 0, 0, 0\n"
                "  math.randomseed(7)\n"
                "  for _ = 1, 20000 do\n"
                "    local b = { species = 'wolf' }\n"
                "    nature.roll(b)\n"
                "    if not seen[b.nature] then seen[b.nature] = true; natures = natures + 1 end\n"
                "    n[#b.quirks + 1] = n[#b.quirks + 1] + 1\n"
                "    for _, q in ipairs(b.quirks) do if nature.find_quirk(q).bad then bad = bad + 1 else good = good + 1 end end\n"
                "    if #b.quirks == 2 and nature.find_quirk(b.quirks[1]).about == nature.find_quirk(b.quirks[2]).about then clash = clash + 1 end\n"
                "  end\n"
                "  local function near(x, want) return math.abs(x - want) < 0.02 and 'ok' or tostring(x) end\n"
                "  emf.reply(string.format('natures %d, none %s, one %s, two %s, bad %s, clash %d', natures, near(n[1] / 20000, 0.60),\n"
                "    near(n[2] / 20000, 0.32), near(n[3] / 20000, 0.08), near(bad / (bad + good), 3 / 13), clash))\n"
                "end)\n");
    CHECK(says(b.reply("beastmaster.odds"), "natures 9, none ok, one ok, two ok, bad ok, clash 0"));
    b.reply("beastmaster.give wolf");
    CHECK(std::regex_search(b.saved(), std::regex("n 0x00000000000000aa [a-z]+ [a-z_,-]+ 0 Wolf")));
}

TEST_CASE("nature: a joined player retrains a beast from the window in the game's look") {
    LookRig b(true, kNatures);
    b.r.fake.net_peer_version = 1;
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    joined_at_stable(b);
    b.r.fake.notes.clear();
    relay_down(b, 2);
    b.look("ev click beast.Tusk");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    b.look("ev click retrain");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    const std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "Tusk needs loyalty 2 or more: retraining costs one."));  // the server answered
}

TEST_CASE("nature: the window in the game's look has the nature, the quirks and Retrain on the card") {
    LookRig b(false, kNatures);
    three_beasts(b);
    at_stable(b);
    b.reply("beastmaster.nature Tusk sturdy lazy");
    press(b, kE);
    b.look("ev click beast.Tusk");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    const std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "|detail H=Tusk,B=,-=Loyalty,-=Strength,-=Monsters,-=State,-=Nature,-=Quirk,-=Deeds,own_mode=Mode: as the others (defending),job=Brings meat and hides>,share=Shared: no,retrain=Retrain~,S=Talents,"));
}

// ---- 1.37.0: what the game adds to a value and takes off again leaves nothing behind ----
namespace {
// The ground under a beast: the game adds 0.5 to the movement multiplier on a path and takes 0.5 off on slow ground,
// as an amount it remembers, and undoes exactly that amount when the beast leaves it.
void ground(BeastRig& b, uint32_t id, float amount) {
    live_of<ecs::Movement>(b, id).dataStorage[1] += amount;
    a_tenth(b);
}
// A wolf out at `factor` times the game's speed, 5 m from its owner.
void at_factor(BeastRig& b, double factor) {
    slow_out(b, factor == 0.9 ? "reckless" : factor == 1.04 ? "calm" : "swift");
    const int points = factor == 1.04 ? 1 : factor > 1.2 ? 3 : 0;
    if (points) {
        at_stable(b);
        b.reply("beastmaster.loyalty Wolf 10");
    }
    for (int i = 0; i < points; ++i) REQUIRE(b.reply("beastmaster.talent Wolf swiftness").rfind("Wolf: ", 0) == 0);
    follows_from(b, 1234, 5);
    b.seconds(1);
    REQUIRE(speed_of(b, 1234) == doctest::Approx(factor));
}
const double kFactors[] = {0.9, 1.04, 1.1, 1.1 * 1.12};
}  // namespace

TEST_CASE("speed: a beast that crosses a path's border 50 times is as fast as before, on the path and beside it") {
    for (const double factor : kFactors) {
        for (const float amount : {0.5f, -0.5f}) {
            CAPTURE(factor);
            CAPTURE(amount);
            BeastRig b(kNatures);
            at_factor(b, factor);
            for (int i = 0; i < 50; ++i) {
                ground(b, 1234, amount);
                if (i == 0 || i == 49) CHECK(speed_of(b, 1234) == doctest::Approx((1 + amount) * factor));
                ground(b, 1234, -amount);
                if (i == 0 || i == 49) CHECK(speed_of(b, 1234) == doctest::Approx(factor));
            }
            CHECK(run_from(b, 1234) == doctest::Approx(4.5 * 0.967 * (std::min)(factor, 1.0)));
        }
    }
}

TEST_CASE("speed: borders crossed while it catches up, 50 times: 6 m/s or the path's more, then its own speed again") {
    for (const double factor : kFactors) {
        CAPTURE(factor);
        BeastRig b(kNatures);
        at_factor(b, factor);
        for (int i = 0; i < 50; ++i) {
            follows_from(b, 1234, 20);
            a_tenth(b);
            if (i % 49 == 0) CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
            ground(b, 1234, 0.5f);
            if (i % 49 == 0) CHECK(speed_of(b, 1234) == doctest::Approx((std::max)(1.5 * factor, kCatch)));
            follows_from(b, 1234, 5);  // it has caught up on the path, and leaves it afterwards
            a_tenth(b);
            if (i % 49 == 0) CHECK(speed_of(b, 1234) == doctest::Approx(1.5 * factor));
            ground(b, 1234, -0.5f);
            if (i % 49 == 0) CHECK(speed_of(b, 1234) == doctest::Approx(factor));
            follows_from(b, 1234, 20);  // and the other way: off slow ground while it catches up
            a_tenth(b);
            ground(b, 1234, -0.5f);
            if (i % 49 == 0) CHECK(speed_of(b, 1234) == doctest::Approx(kCatch));
            ground(b, 1234, 0.5f);
            follows_from(b, 1234, 5);
            a_tenth(b);
            if (i % 49 == 0) CHECK(speed_of(b, 1234) == doctest::Approx(factor));
        }
    }
}

TEST_CASE("speed: what we added comes off whatever the game changed in the same moment: not ours any more, or no more of it") {
    for (const double factor : kFactors) {
        CAPTURE(factor);
        BeastRig b(kNatures);
        at_factor(b, factor);
        follows_from(b, 1234, 20);
        a_tenth(b);
        live_of<ecs::Movement>(b, 1234).dataStorage[1] += 0.5f;  // not seen yet when it stops being ours
        component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
        a_tenth(b);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.5));
        live_of<ecs::Movement>(b, 1234).dataStorage[1] -= 0.5f;
        b.seconds(2);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    }
    BeastRig b(kNatures);
    at_factor(b, 1.1);
    ground(b, 1234, 0.5f);
    live_of<ecs::Movement>(b, 1234).dataStorage[1] -= 0.5f;
    b.reply("beastmaster.nature Wolf calm");  // the same moment
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("speed: another creature on the beast's id gets nothing of ours taken off or put on") {
    BeastRig b(kNatures);
    at_factor(b, 1.1);
    component<ecs::SpawnTime>(b.r.fake, 1234).spawnTime.value = kSpawnNs + 5000000000LL;
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    live_of<ecs::Movement>(b, 1234).dataStorage[1] = 1.0f;
    b.seconds(2);
    CHECK(speed_of(b, 1234) == 1.0f);
}

TEST_CASE("speed: sent home and called again it starts from its new creature's speed") {
    BeastRig b(kNatures);
    at_factor(b, 1.1);
    ground(b, 1234, 0.5f);
    b.reply("beastmaster.dismiss Wolf");
    CHECK(contains(b.r.fake.destroyed, 1234));
    next_beast(b, 1235);
    slow_kind(b, 1235);
    b.seconds(11);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    follows_from(b, 1235, 5);
    b.seconds(1);
    CHECK(speed_of(b, 1235) == doctest::Approx(1.1));
    for (int i = 0; i < 50; ++i) ground(b, 1235, i % 2 ? -0.5f : 0.5f);
    CHECK(speed_of(b, 1235) == doctest::Approx(1.1));
}

TEST_CASE("speed: after a reload of the script on a path the old creature goes, and the new one starts from its own speed") {
    auto settings = kNatures;
    settings["home_beasts"] = "0";
    BeastRig b(settings);
    at_factor(b, 1.1);
    b.seconds(3);
    ground(b, 1234, 0.5f);
    b.spawnable(1);
    slow_kind(b, 1235);
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(10);
    CHECK(contains(b.r.fake.destroyed, 1234));
    REQUIRE(b.r.fake.spawns.size() == 2);
    CHECK(speed_of(b, 1235) == doctest::Approx(1.1));
    ground(b, 1235, 0.5f);
    ground(b, 1235, -0.5f);
    CHECK(speed_of(b, 1235) == doctest::Approx(1.1));
}

TEST_CASE("speed: stopped by the game (0 or less) it stands, and runs as before once that is over") {
    for (const float amount : {-1.0f, -1.1f}) {
        CAPTURE(amount);
        BeastRig b(kNatures);
        at_factor(b, 1.1);
        ground(b, 1234, amount);
        CHECK(speed_of(b, 1234) == doctest::Approx(0.0));
        b.seconds(1);
        CHECK(speed_of(b, 1234) == doctest::Approx(0.0));
        ground(b, 1234, -amount);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.1));
    }
}

TEST_CASE("damage: what the game adds to a beast's damage and takes off again, 50 times, leaves nothing behind") {
    BeastRig b(kNatures);
    slow_out(b, "fierce");
    const double own = 1.15 * 1.1;
    REQUIRE(damage_of(b, 1234) == doctest::Approx(own));
    for (int i = 0; i < 50; ++i) {
        live_of<ecs::DamageMod>(b, 1234).dataStorage[2] += 0.25f;
        if (i % 3 == 0) b.reply("beastmaster.nature Wolf fierce");  // its strength is worked out in the same moment
        b.seconds(2);
        if (i % 49 == 0) CHECK(damage_of(b, 1234) == doctest::Approx(1.25 * own));
        live_of<ecs::DamageMod>(b, 1234).dataStorage[2] -= 0.25f;
        b.seconds(2);
        if (i % 49 == 0) CHECK(damage_of(b, 1234) == doctest::Approx(own));
    }
    live_of<ecs::DamageMod>(b, 1234).dataStorage[2] = 2.0f;  // the rescale to a level sets it outright
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).lastDamageMultiplier = 2.0f;
    b.seconds(2);
    CHECK(damage_of(b, 1234) == doctest::Approx(2 * own));
}

// ---- treats, happiness and armour (care.lua) ----
namespace {
const std::map<std::string, std::string> kCare = {{"happiness", "1"}, {"armour", "1"}, {"beast_health", "100"}, {"beast_damage", "100"}};
constexpr uint32_t kFur = 0x4d0a0011, kBones = 0x4d0a0012, kIron = 0x4d0a0013;
struct CareRig : BeastRig {
    explicit CareRig(const std::map<std::string, std::string>& settings = kCare) : BeastRig(settings) {
        r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
        r.fake.item_names[kFur] = "Material_T1_Dried_Fur";
        r.fake.item_names[kBones] = "Material_T1_Bones";
        r.fake.item_names[kIron] = "Material_T4_Iron_Bar";
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
    }
    void wolf() {
        reply("beastmaster.give wolf");
        next_beast(*this, 1234);
        REQUIRE(reply("beastmaster.call Wolf").find("comes") != std::string::npos);
        seconds(1);
        r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
        r.fake.attrs[{1234, EMF_ATTR_MAX_HEALTH}] = 100;
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
    }
    // the last thing asked from the bag is answered: all of it was there, or nothing
    void paid(uint32_t item, uint32_t count, bool there = true) {
        REQUIRE_FALSE(r.fake.takes.empty());
        const EmfItemsRequest t = r.fake.takes.back();
        CHECK(t.item == item);
        CHECK(t.count == count);
        t.cb(kServer, t.entity, t.item, t.count, there ? t.count : 0, t.user);
        seconds(1);
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
    }
    // a hit that took `loss` from the wolf; its health after it and what its armour gave back
    int hit(int loss) {
        creature(*this, 900, 0, 8, kSkeletonFoe);
        r.fake.attrs[{1234, EMF_ATTR_HEALTH}] -= loss;
        auto e = hit_event(900, 1234);
        const int32_t change = -loss;
        std::memcpy(&e[offsetof(ecs::HitEvent, healthChange)], &change, 4);
        deliver(r.fake, "HitEvent", e);
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
        return static_cast<int>(r.fake.attrs[{1234, EMF_ATTR_HEALTH}]);
    }
};
}  // namespace

TEST_CASE("care: a treat costs its bait, heals 25 %, gives 5 % for 30 minutes; a second one starts the time again; the time is kept") {
    CareRig b;
    b.wolf();
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 40;
    const double plain = now_of<ecs::DamageMod>(b, 1234).dataStorage[2];
    b.reply("beastmaster.treat Wolf");
    CHECK(says(b.reply("beastmaster.treat Wolf"), "your bag is being checked"));  // not paid twice
    CHECK(b.r.fake.takes.size() == 1u);
    b.paid(kLeanMeat, 1);
    CHECK(b.noted("Wolf liked that: happy for 30 min."));
    CHECK(b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] >= 65);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(plain * 1.05));
    CHECK(says(b.saved(), "h 0x00000000000000aa 1800 0 0.0000 Wolf"));
    CHECK(says(b.reply("beastmaster.talents Wolf"), "Happy, 30 min: +5 % damage and health"));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    CHECK(says(b.reply("beastmaster.treat Wolf"), "Wolf just had a treat."));
    b.seconds(61);
    CHECK(std::regex_search(b.saved(), std::regex("h 0x00000000000000aa 17[0-9][0-9] 0 0.0000 Wolf")));
    b.reply("beastmaster.treat Wolf");
    b.paid(kLeanMeat, 1);
    CHECK(says(b.saved(), "h 0x00000000000000aa 1800 0 0.0000 Wolf"));
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(plain * 1.05));  // not twice
}

TEST_CASE("care: with milestones a treat's happy time is longer, also over a save") {
    CareRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Wolf\nms 0x00000000000000aa alpha,bond,friend\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.reply("beastmaster.treat Wolf");
    b.paid(kLeanMeat, 1);
    CHECK(b.noted("Wolf liked that: happy for 60 min."));
    CHECK(says(b.saved(), "h 0x00000000000000aa 3600 0 0.0000 Wolf"));
    CHECK(says(b.reply("beastmaster.treat Wolf"), "Wolf just had a treat."));
    const std::string saved = b.saved();
    CareRig c;
    write(c.data, saved);
    c.r.fake.session = 2;
    fire_load(1);
    c.seconds(1);
    CHECK(says(c.reply("beastmaster.talents Wolf"), "Happy, 60 min: +5 % damage and health"));  // no stronger, only longer
}

TEST_CASE("care: happiness runs out by itself, and a beast is then as strong as before; with no bait in the bag nothing happens") {
    CareRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Wolf\nh 0x00000000000000aa 5 0 0.0000 Wolf\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15 * 1.05));
    b.seconds(6);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
    CHECK(says(b.reply("beastmaster.talents Wolf"), "Content (a treat makes it happy)"));
    b.reply("beastmaster.treat Wolf");
    b.paid(kLeanMeat, 1, false);
    CHECK(b.noted("You need 1 Lean Meat in your bag."));
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
}

TEST_CASE("care: armour takes hits until it is worn through, a repair costs by the wear; a killing blow still kills") {
    CareRig b;
    b.wolf();
    CHECK(says(b.reply("beastmaster.repair Wolf"), "Wolf wears no armour."));
    CHECK(b.hit(10) == 90);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    b.reply("beastmaster.armour bone Wolf");
    b.paid(kBones, 20);
    CHECK(b.noted("Wolf wears bone armour now."));
    CHECK(says(b.reply("beastmaster.armour hide Wolf"), "Wolf wears bone armour already."));
    CHECK(says(b.reply("beastmaster.repair Wolf"), "Wolf's armour is whole."));
    CHECK(b.hit(10) == 100);  // 10 of its 25
    CHECK(b.hit(30) == 85);   // the last 15
    CHECK(b.noted("Wolf's armour is broken: repair it on its card at a stable."));
    CHECK(b.hit(10) == 75);
    CHECK(says(b.reply("beastmaster.talents Wolf"), "Armour: Bone, broken"));
    b.reply("beastmaster.repair Wolf");
    b.paid(kBones, 6);
    CHECK(says(b.saved(), "h 0x00000000000000aa 0 2 1.0000 Wolf"));
    CHECK(b.hit(5) == 75);
    b.reply("beastmaster.repair Wolf");  // a fifth worn: 2 of 6
    b.paid(kBones, 2);
    CHECK(b.hit(75) == 0);  // no health left: armour gives nothing back
}

TEST_CASE("care: a passive beast ducks away: it takes half of each hit, its armour the rest; in the other modes and from a killing blow, no help") {
    CareRig b;
    b.wolf();
    CHECK(b.hit(20) == 80);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    CHECK(says(b.reply("beastmaster.mode Wolf passive"), "takes half the damage"));
    CHECK(b.hit(20) == 90);
    CHECK(b.hit(90) == 0);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    b.reply("beastmaster.armour bone Wolf");
    b.paid(kBones, 20);
    CHECK(b.hit(20) == 100);  // 10 of its armour's 25
    CHECK(b.hit(40) == 95);   // half, then the last 15
    b.reply("beastmaster.mode Wolf defending");
    CHECK(b.hit(20) == 75);
}

TEST_CASE("care: armour rests while Guard holds a beast's health, and Second Wind's last health point is not armour's") {
    CareRig b;
    b.wolf();
    b.reply("beastmaster.loyalty Wolf 5");
    at_stable(b);
    b.reply("beastmaster.talent Wolf guard");
    b.reply("beastmaster.armour metal Wolf");
    b.paid(kIron, 10);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    CHECK(b.hit(20) == 100);  // Guard's, healed once
    b.reply("beastmaster.repair Wolf");
    CHECK(b.r.fake.takes.size() == 1u);  // the armour is whole
    b.seconds(5);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    CHECK(b.hit(99) == 1);
}

TEST_CASE("care: a beast released before the bag answers gives the things back; a pack beast takes neither; off, nothing shows or acts") {
    {
        CareRig b;
        b.reply("beastmaster.give wolf");
        at_stable(b);
        b.reply("beastmaster.armour hide Wolf");
        b.reply("beastmaster.release Wolf");
        b.reply("beastmaster.release Wolf");
        const size_t gives = b.r.fake.gives.size();
        b.paid(kFur, 10);
        REQUIRE(b.r.fake.gives.size() == gives + 1);
        CHECK(b.r.fake.gives.back().count == 10u);
        write(b.data, "b 0x00000000000000aa packllama 0 0 Llama\n");
        b.r.fake.session = 2;
        fire_load(1);
        b.seconds(1);
        CHECK(says(b.reply("beastmaster.treat Llama"), "A pack beast takes no treats."));
        CHECK(says(b.reply("beastmaster.armour hide Llama"), "A pack beast wears no armour."));
        CHECK(says(b.reply("beastmaster.armour gold Llama"), "armour"));
    }
    CareRig b({{"beast_health", "100"}, {"beast_damage", "100"}});
    write(b.data, "b 0x00000000000000aa wolf 0 0 Wolf\nh 0x00000000000000aa 900 3 0.5000 Wolf\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Wolf").find("comes") != std::string::npos);
    b.seconds(1);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    b.r.fake.attrs[{1234, EMF_ATTR_MAX_HEALTH}] = 100;
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(1.15));
    CHECK(b.hit(10) == 90);
    CHECK(says(b.reply("beastmaster.treat Wolf"), "Treats are off"));
    CHECK_FALSE(says(b.reply("beastmaster.talents Wolf"), "Armour"));
    b.reply("beastmaster.mode passive");
    b.seconds(1);
    CHECK(says(b.saved(), "h 0x00000000000000aa 900 3 0.5000 Wolf"));  // kept
}

TEST_CASE("care: Feed at your own beast is a treat; the beast line says happy") {
    CareRig b;
    b.wolf();
    b.look(1, 0, 10.5, 0, 0);
    place(b.r.fake, 1234, 0, 10, 5);
    b.seconds(1);
    b.reply("beastmaster.feed");
    b.paid(kLeanMeat, 1);
    CHECK(b.noted("Wolf liked that"));
    b.seconds(1);
    CHECK(b.hud("out").find("Wolf (out, happy)") != std::string::npos);
}

TEST_CASE("care: a joined player's Treat is paid from their own bag") {
    std::map<std::string, std::string> on = kCare;
    LookRig b(true, on);
    b.r.fake.net_peer_version = 1;
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    joined_at_stable(b);
    relay_down(b, 2);
    b.look("ev click beast.Tusk");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    CHECK(kiln_has(b.look(), "treat=Treat"));
    b.look("ev click treat");
    relay_up(b, 2, 0xBB);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    REQUIRE(b.r.fake.takes.size() == 1u);
    CHECK(b.r.fake.takes.back().entity == 2u);
}

TEST_CASE("care: the card has the mood, the armour and their buttons; Treat pays from the bag") {
    LookRig b(false, kCare);
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    b.look("ev click beast.Fang");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "-=Mood,-=Armour,treat=Treat,own_mode=Mode: as the others (defending),job=Brings meat and hides>,share=Shared: no,armour.1=Armour: Hide,armour.2=Bone>,armour.3=Metal>,S=Talents,"));
    b.look("ev click treat");
    REQUIRE(b.r.fake.takes.size() == 1u);
    const EmfItemsRequest t = b.r.fake.takes.back();
    t.cb(kServer, t.entity, t.item, t.count, 1, t.user);
    b.seconds(2);
    CHECK(b.noted("Fang liked that"));
    // only better armour than it wears is offered; what is for good stands last
    b.r.fake.takes.clear();
    b.r.fake.item_names[kBones] = "Material_T1_Bones";
    b.look("ev click armour.2");
    REQUIRE(b.r.fake.takes.size() == 1u);
    const EmfItemsRequest bone = b.r.fake.takes.back();
    bone.cb(kServer, bone.entity, bone.item, bone.count, bone.count, bone.user);
    b.seconds(2);
    s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "share=Shared: no,armour.3=Armour: Metal,S=Talents,"));
    CHECK(kiln_has(s, "repair=Repair~"));
    CHECK(kiln_has(b.look("end"), ",release=Release"));
}

// ---- a beast's armour can be seen (look.lua) ----
namespace {
constexpr const char* kWhiteWolf = "856d751b-f604-4237-b14d-06833ad90ea2";
constexpr const char* kWhiteWolfHide = "3a9be7c7-409e-47db-82d4-f46b337bebd4";
constexpr const char* kWhiteWolfBone = "cc1a9ef7-b370-530d-8293-9aef19938bd6";
constexpr const char* kWhiteWolfMetal = "48617f47-5be4-5ed3-8351-06606b3cd790";
struct ArmourLook : CareRig {
    explicit ArmourLook(const std::map<std::string, std::string>& settings = kCare) : CareRig(settings) {}
    // White Fang, a white wolf in armour `h` ("0 1 1.0000": hide, whole; "" none), is out as 1234, well; a second creature waits.
    void out(const std::string& h, const std::string& kind = "white_wolf") {
        write(data, "b 0x00000000000000aa " + kind + " 0 0 Fang\n" + (h.empty() ? "" : "h 0x00000000000000aa " + h + " Fang\n"));
        r.fake.session = 2;
        fire_load(1);
        seconds(1);
        next_beast(*this, 1234);
        REQUIRE(reply("beastmaster.call Fang").find("comes") != std::string::npos);
        well(1234);
        seconds(1);
        for (uint32_t id : {1235u, 1236u}) {
            const uint32_t next = r.fake.next_spawn_id;
            r.fake.next_spawn_id = id;
            next_beast(*this, id);
            r.fake.next_spawn_id = next;
        }
    }
    void well(uint32_t id) {
        r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 100;
        r.fake.attrs[{id, EMF_ATTR_MAX_HEALTH}] = 100;
    }
    void set(const char* key, const char* value) {
        r.fake.settings[std::string("beastmaster.") + key] = value;
        for (auto& [mod, cb] : r.fake.setting_watchers)
            if (mod == "beastmaster") cb.first(kServer, "beastmaster", key, cb.second);
    }
    size_t spawns() { return r.fake.spawns.size(); }
    bool last(const char* guid) { return spawned_as(r.fake.spawns.back(), guid); }
};
}  // namespace

TEST_CASE("armour look: a beast in armour comes in its armoured body of that tier, also broken; bare or with the setting off: plain") {
    const auto comes_as = [](const std::string& h, const char* guid, std::map<std::string, std::string> settings = kCare) {
        CAPTURE(h);
        ArmourLook b(settings);
        b.out(h);
        CHECK(b.spawns() == 1u);
        CHECK(b.last(guid));
        b.seconds(12);
        CHECK(b.spawns() == 1u);  // and stays as it is
        CHECK(b.host->status(b.id) == "running");
    };
    comes_as("0 1 1.0000", kWhiteWolfHide);
    comes_as("0 1 0.0100", kWhiteWolfHide);
    comes_as("", kWhiteWolf);
    comes_as("0 1 0.0000", kWhiteWolfHide);
    comes_as("0 2 1.0000", kWhiteWolfBone);
    comes_as("0 2 0.0000", kWhiteWolfBone);
    comes_as("0 3 1.0000", kWhiteWolfMetal);
    auto off = kCare;
    off["armour_shows"] = "0";
    comes_as("0 1 1.0000", kWhiteWolf, off);
    off = kCare;
    off["armour"] = "0";
    comes_as("0 1 1.0000", kWhiteWolf, off);
}

TEST_CASE("armour look: every coloured wolf and every bear has a body in each tier in its own coat, and is plain without that pack") {
    struct Kind {
        const char *id, *plain, *body[3];
    };
    for (const Kind& k : std::initializer_list<Kind>{
             {"black_wolf", "53ae5a6f-8cbc-4294-813c-155894104aec",
              {"83a28572-6c57-5f40-a4fd-c5fb54cbe379",
               "6a350ac0-969f-5857-a8f5-89f1c307f7a5",
               "4d274e55-1fdb-5bc3-8e11-9272514d4c5f"}},
             {"red_wolf", "54f4bc35-24fe-4a9f-8456-98e5d1f60587",
              {"29a98d25-5d07-588b-be45-c971789501bd",
               "dc6d1c74-b2d4-5b95-a281-b7556a14319e",
               "bea820b1-f4bd-51ce-99e0-8f26aa53d46a"}},
             {"frost_wolf", "35abf1cd-df97-4df5-a502-530a81d107dc",
              {"9b30a068-2b2c-5cab-8ec0-60f48b6ebf60",
               "2271e9d9-5774-5977-88b2-61ff8717e614",
               "57ac908d-1188-5d9d-9010-c948449edac6"}},
             {"brown_bear", "ebb758bf-64b9-4b77-ad45-931e2dcfa78c",
              {"c041d7b9-8149-53b5-9c9d-70fd21b9e2da",
               "9a8ad95b-89c5-5297-99c8-1fdaf580bd85",
               "78e8b58e-02fc-52b0-b9f4-357b81fca3a6"}},
             {"black_bear", "797eac81-cf61-413b-8ae4-81297aac0ae6",
              {"8e6492fd-74f5-5f9e-af20-d6153df6139c",
               "79873d33-7560-50df-9602-bbec1a3505f8",
               "04d97a23-5027-5bed-9e42-0119ed81aca3"}},
             {"snow_bear", "8027e2cc-db55-4242-9977-a0dcf5fabbb6",
              {"77de76fc-8ddc-5db8-873b-b014efc93e50",
               "2240b1cc-160f-5df3-8f17-6b71d4333c90",
               "f537ccaa-ec30-5dd8-9903-d7534c432f0e"}},
             {"cinnamon_bear", "ffa09987-f202-43c0-915c-cbcee5fe02c8",
              {"80d3caad-6cc0-556d-b6d6-bf03c69f85ef",
               "094abddd-9196-534c-89b6-7d54aa1c80bc",
               "4f8abc1c-7404-51f7-a5fd-cf31f20795e7"}},
             {"honey_bear", "7773ad89-5e94-4f3e-ad0e-5aa124c91a1a",
              {"addea06b-6401-57b6-ae04-edeb336cce8b",
               "e4e61f6e-bd84-5139-a09e-aaf212ad5427",
               "c8e18ebf-8b14-511e-9c54-d70d9253f5d7"}},
             {"bear", "b3a7c2e1-5f4d-4c8b-9e21-7a0d4b6e2f02",
              {"8c0222f7-9327-516d-a433-f575ae42164d",
               "40afac33-b021-5b20-9914-a4730f12fd0f",
               "58c777be-aa3b-5a86-963c-4100e5e95902"}}}) {
        CAPTURE(k.id);
        for (const bool pack : {true, false}) {
            for (int tier : {0, 1, 2}) {
                CAPTURE(tier);
                ArmourLook b;
                if (!pack)
                    for (const char* t : k.body) b.r.fake.missing_templates.insert(guid_bytes(t));
                b.out("0 " + std::to_string(tier + 1) + " 1.0000", k.id);
                CHECK(b.last(pack ? k.body[tier] : k.plain));
                CHECK(b.host->status(b.id) == "running");
            }
        }
    }
}

TEST_CASE("armour look: a tier the game has no body for shows the next lower one it has (an older armour pack), and plain only without any") {
    ArmourLook b;  // a pack with hide only
    for (const char* t : {kWhiteWolfBone, kWhiteWolfMetal}) b.r.fake.missing_templates.insert(guid_bytes(t));
    b.out("0 3 1.0000");
    CHECK(b.spawns() == 1u);
    CHECK(b.last(kWhiteWolfHide));
    b.seconds(30);
    CHECK(b.spawns() == 1u);
    CHECK_FALSE(destroyed(b, 1234));
    CHECK(b.host->status(b.id) == "running");
    ArmourLook c;  // put on while it is out, hide before
    for (const char* t : {kWhiteWolfBone, kWhiteWolfMetal}) c.r.fake.missing_templates.insert(guid_bytes(t));
    c.out("0 1 1.0000");
    c.seconds(6);
    c.reply("beastmaster.armour bone Fang");
    c.paid(kBones, 20);
    c.seconds(30);
    CHECK(c.spawns() == 1u);
    CHECK_FALSE(destroyed(c, 1234));
    ArmourLook d;  // the same on a bare one
    for (const char* t : {kWhiteWolfBone, kWhiteWolfMetal}) d.r.fake.missing_templates.insert(guid_bytes(t));
    d.out("");
    d.seconds(6);
    d.reply("beastmaster.armour bone Fang");
    d.paid(kBones, 20);
    d.seconds(30);
    CHECK(d.spawns() == 2u);
    CHECK(d.last(kWhiteWolfHide));
    CHECK(destroyed(d, 1234));
}

TEST_CASE("armour look: a kind whose own list has no body for its tier shows the next lower one; one in hide never a higher one") {
    for (const bool lower : {true, false}) {
        CAPTURE(lower);
        ArmourLook b;
        b.edit_main("local wild_mod = require(\"wild\")\n", std::string("require(\"species\").by_id(\"white_wolf\").armoured = { [") +
            (lower ? "1" : "2") + "] = \"" + kWhiteWolfHide + "\" }\nlocal wild_mod = require(\"wild\")\n");
        b.out(lower ? "0 3 1.0000" : "0 1 1.0000");
        CHECK(b.last(lower ? kWhiteWolfHide : kWhiteWolf));
        CHECK(b.host->status(b.id) == "running");
    }
}

TEST_CASE("armour look: without the body in the game the beast is plain, and never spawned anew") {
    ArmourLook b;
    b.r.fake.missing_templates.insert(guid_bytes(kWhiteWolfHide));
    b.out("0 1 1.0000");
    CHECK(b.last(kWhiteWolf));
    b.seconds(20);
    CHECK(b.spawns() == 1u);
    ArmourLook c;  // put on while it is out
    c.r.fake.missing_templates.insert(guid_bytes(kWhiteWolfHide));
    c.out("");
    c.seconds(6);
    c.reply("beastmaster.armour hide Fang");
    c.paid(kFur, 10);
    c.seconds(20);
    CHECK(c.spawns() == 1u);
    CHECK_FALSE(destroyed(c, 1234));
}

TEST_CASE("armour look: put on while the beast is out it changes on its spot, once; broken and repaired it keeps that look") {
    ArmourLook b;
    b.out("");
    b.seconds(6);
    place(b.r.fake, 1234, 2, 10, 3);
    b.reply("beastmaster.armour hide Fang");
    b.paid(kFur, 10);
    b.seconds(1);
    REQUIRE(b.spawns() == 2u);
    CHECK(b.last(kWhiteWolfHide));
    CHECK(b.r.fake.spawns.back().x == doctest::Approx(2));
    CHECK(b.r.fake.spawns.back().z == doctest::Approx(3));
    CHECK(std::count(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), 1234u) == 1);
    CHECK(b.faction(1235) == kPlayerAlly);
    CHECK(b.reply("beastmaster.list").find("loyalty 1, out") != std::string::npos);
    b.well(1235);
    b.seconds(10);
    CHECK(b.spawns() == 2u);
    // worn through in a fight: it stays on
    creature(b, 900, 0, 8, kSkeletonFoe);
    b.r.fake.attrs[{1235, EMF_ATTR_HEALTH}] = 60;
    auto e = hit_event(900, 1235);
    const int32_t change = -40;
    std::memcpy(&e[offsetof(ecs::HitEvent, healthChange)], &change, 4);
    deliver(b.r.fake, "HitEvent", e);
    CHECK(b.noted("Fang's armour is broken: repair it on its card at a stable."));
    b.well(1235);
    b.seconds(20);
    CHECK(b.spawns() == 2u);
    CHECK_FALSE(destroyed(b, 1235));
    CHECK(b.reply("beastmaster.talents Fang").find("Hide, broken") != std::string::npos);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}

TEST_CASE("armour look: the setting Show beast armour changes a beast that is out; a refused spawn keeps the one there is") {
    ArmourLook b;
    b.out("0 1 1.0000");
    b.seconds(6);
    b.r.fake.spawn_fails = true;
    b.set("armour_shows", "0");
    b.seconds(2);
    CHECK_FALSE(destroyed(b, 1234));
    b.r.fake.spawn_fails = false;
    b.seconds(1);
    REQUIRE(b.spawns() == 2u);
    CHECK(b.last(kWhiteWolf));
    CHECK(destroyed(b, 1234));
}

TEST_CASE("armour look: a beast that is out changes its look after the fight and healed, not before") {
    ArmourLook b;
    b.out("0 1 1.0000");
    b.seconds(6);
    creature(b, 900, 0, 8, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(900, 1234));
    b.set("armour_shows", "0");
    b.seconds(3);
    CHECK(b.spawns() == 1u);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 10;
    b.seconds(4);
    CHECK(b.spawns() == 1u);  // still healing
    b.well(1234);
    b.seconds(2);
    REQUIRE(b.spawns() == 2u);
    CHECK(b.last(kWhiteWolf));
    CHECK(destroyed(b, 1234));
}

TEST_CASE("armour look: one told to Stay changes on its spot and stays there") {
    ArmourLook b;
    b.out("");
    b.seconds(6);
    REQUIRE(b.reply("beastmaster.stay").find("stays here") != std::string::npos);
    b.seconds(1);
    const size_t before = b.spawns();  // the spot has a mark, a spawn of its own
    b.reply("beastmaster.armour hide Fang");
    b.paid(kFur, 10);
    b.seconds(2);
    REQUIRE(b.spawns() == before + 1);
    CHECK(b.last(kWhiteWolfHide));
    CHECK(destroyed(b, 1234));
    CHECK(b.reply("beastmaster.list").find("out, stays") != std::string::npos);
    CHECK(b.guards().back() == std::make_pair(1236u, 1235u));  // the new one guards the same mark
    b.seconds(8);
    CHECK(b.spawns() == before + 1);
}

TEST_CASE("armour look: a beast at home wears it too, and changes there when it is put on") {
    for (const bool pack : {true, false}) {
        CAPTURE(pack);
        ArmourLook b;
        if (!pack) b.r.fake.missing_templates.insert(guid_bytes(kWhiteWolfHide));
        home_save(b, "b 0x00000000000000aa white_wolf 0 0 Fang\n");
        large_stable(b, 950, 10, 0);
        homes_ready(b, 2);
        b.seconds(32);
        REQUIRE(b.spawns() == 1u);
        CHECK(b.last(kWhiteWolf));
        b.reply("beastmaster.armour hide Fang");
        b.paid(kFur, 10);
        b.seconds(3);
        REQUIRE(b.spawns() == (pack ? 2u : 1u));
        CHECK(destroyed(b, 1234) == pack);
        if (pack) CHECK(b.last(kWhiteWolfHide));
        b.seconds(20);
        CHECK(b.spawns() == (pack ? 2u : 1u));
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    }
}

// --- abilities (1.29.0): what a kind does to a foe by itself -----------------------------------------------------------
namespace {
using Dealt = std::tuple<uint32_t, uint32_t, int32_t>;
struct AbilityRig : BeastRig {
    explicit AbilityRig(const std::string& kind, int loyalty = 2, const char* on = "1")
        : BeastRig(std::map<std::string, std::string>{{"abilities", on}}) {
        reply("beastmaster.give " + kind);
        const std::string pet = "1";  // the first on the list
        reply("beastmaster.loyalty " + pet + " " + std::to_string(loyalty));
        next_beast(*this, 1234);
        const std::string said = reply("beastmaster.call " + pet);
        REQUIRE_MESSAGE(said.find("comes") != std::string::npos, said);
        creature(*this, 70, 0, 10, kSkeletonFoe);
        r.fake.attrs[{70, EMF_ATTR_HEALTH}] = r.fake.attrs[{70, EMF_ATTR_MAX_HEALTH}] = 1000;
        seconds(1);
        clear();
    }
    void clear() {
        r.fake.damages.clear();
        r.fake.buff_asks.clear();
    }
    void bite(uint32_t target = 70, int32_t change = -50) {
        deliver(r.fake, "HitEvent", hit(1234, target, change));
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
    }
    // the damage dealt so far comes back as the game's hit events
    void echo() {
        const auto dealt = r.fake.damages;
        for (const auto& [from, to, amount] : dealt) deliver(r.fake, "HitEvent", hit(from, to, -amount));
    }
};
}  // namespace

TEST_CASE("ability: a wolf's bite slows the foe for 6 s, then rests 15 s; not at loyalty 1, not when it deals nothing, not when off") {
    AbilityRig b("wolf");
    b.bite(70, 0);
    CHECK(b.r.fake.buff_asks.empty());
    b.bite();
    REQUIRE(b.r.fake.buff_asks.size() == 1u);
    CHECK(b.r.fake.buff_asks[0].type == 3354069196u);
    CHECK(b.r.fake.buff_asks[0].target == 70u);
    CHECK(b.r.fake.buff_asks[0].source == 1234u);
    CHECK(b.r.fake.buff_asks[0].ns == 6'000'000'000LL);
    b.seconds(13);
    b.bite();
    CHECK(b.r.fake.buff_asks.size() == 1u);
    b.seconds(3);
    b.bite();
    CHECK(b.r.fake.buff_asks.size() == 2u);
    CHECK(b.r.fake.damages.empty());

    AbilityRig young("wolf", 1);
    young.bite();
    CHECK(young.r.fake.buff_asks.empty());
    AbilityRig off("wolf", 2, "0");
    off.bite();
    CHECK(off.r.fake.buff_asks.empty());
}

TEST_CASE("ability: never on a player or a player's ally; a refused debuff does not start the rest") {
    AbilityRig b("wolf");
    creature(b, 80, 5, 5, kPlayerAlly);
    b.bite(2);
    b.bite(80);
    CHECK(b.r.fake.buff_asks.empty());
    b.r.fake.buff_ok = false;
    b.bite();
    b.r.fake.buff_ok = true;
    b.clear();
    b.bite();
    CHECK(b.r.fake.buff_asks.size() == 1u);
}

TEST_CASE("ability: a boar pins a foe for 2.5 s, but not a boss") {
    AbilityRig b("boar");
    component<ecs::Boss>(b.r.fake, 70);
    b.bite();
    CHECK(b.r.fake.buff_asks.empty());
    creature(b, 71, 0, 12, kSkeletonFoe);
    b.bite(71, -10);
    REQUIRE(b.r.fake.buff_asks.size() == 1u);
    CHECK(b.r.fake.buff_asks[0].type == 2202972840u);
    CHECK(b.r.fake.buff_asks[0].ns == 2'500'000'000LL);
}

TEST_CASE("ability: a sabretooth's Rend and a rat's Venom deal 60 % of the bite over 5 and 6 s, one hit a second, and set nothing off") {
    for (const auto& [kind, hits, amount] : {std::tuple{"sabretooth", 5u, 6}, std::tuple{"rat", 6u, 5}}) {
        CAPTURE(kind);
        AbilityRig b(kind);
        b.bite();
        CHECK(b.r.fake.damages.empty());
        for (int i = 0; i < 9; ++i) {
            b.seconds(1);
        }
        REQUIRE(b.r.fake.damages.size() == hits);
        for (const auto& d : b.r.fake.damages) CHECK(d == Dealt{1234, 70, amount});
        CHECK(b.r.fake.buff_asks.empty());
    }
    AbilityRig dead("sabretooth");
    dead.bite();
    dead.seconds(2);
    dead.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;  // the wound ends with the foe
    const size_t n = dead.r.fake.damages.size();
    dead.seconds(4);
    CHECK(dead.r.fake.damages.size() == n);
}

TEST_CASE("effects: each hit of a wound is seen at the foe, by the game's own effect; one the game refuses is asked for once") {
    AbilityRig b("sabretooth");
    b.r.fake.settings["beastmaster.effects"] = "1";
    b.r.fake.spawns.clear();
    b.bite();
    b.seconds(9);
    REQUIRE(b.r.fake.spawns.size() == 5);
    for (const auto& s : b.r.fake.spawns) CHECK(guid_text(s.guid) == "155a3096-7dbf-429c-b909-4f6096f7e1ec");

    AbilityRig no("rat");
    no.r.fake.settings["beastmaster.effects"] = "1";
    no.r.fake.spawns.clear();
    no.r.fake.spawn_fails = true;
    no.bite();
    no.seconds(9);
    CHECK(no.r.fake.spawns.size() <= 1);
    CHECK(no.r.fake.damages.size() == 6);  // the wound does not need it
}

TEST_CASE("ability: a bear's Sunder: beasts deal 20 % more to that foe for 5 s; the extra hit itself adds nothing") {
    AbilityRig b("bear");
    b.bite();
    CHECK(b.r.fake.damages.empty());
    b.bite();
    REQUIRE(b.r.fake.damages.size() == 1u);
    CHECK(b.r.fake.damages[0] == Dealt{1234, 70, 10});
    b.echo();
    CHECK(b.r.fake.damages.size() == 1u);
    b.seconds(6);
    b.bite();
    CHECK(b.r.fake.damages.size() == 1u);
}

TEST_CASE("ability: the card says it, and from which loyalty") {
    std::map<std::string, std::string> on{{"abilities", "1"}};
    LookRig b(false, on);
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    b.look("ev click beast.Fang");
    const std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "-=Ability"));
}

namespace {
constexpr const char* kFrostFx = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e701";
constexpr const char* kFireFx = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e702";
constexpr const char* kPoisonFx = "7c1f4b52-93de-4c0a-8f36-2b5a90d1e703";
}  // namespace

TEST_CASE("ability: a frost wolf's Frost Breath slows the bitten foe and up to two more near it for 4 s, in place of Hamstring") {
    AbilityRig b("frost_wolf");
    place(b.r.fake, 1234, 0, 10, 7);
    creature(b, 71, 2, 10, kSkeletonFoe);
    creature(b, 72, 0, 13, kSkeletonFoe);
    creature(b, 73, -3, 10, kSkeletonFoe);    // the third near it: one too many
    creature(b, 74, 0, 16, kSkeletonFoe);     // 6 m from the bitten one
    creature(b, 75, 1, 10, kPlayerAlly);
    creature(b, 76, 1, 11, kWildlifeAnimal);  // no foe: it did nothing
    b.r.fake.spawns.clear();
    b.bite();
    REQUIRE(b.r.fake.buff_asks.size() == 3u);
    std::set<uint32_t> hit_ids;
    for (const auto& a : b.r.fake.buff_asks) {
        CHECK(a.type == 3354069196u);
        CHECK(a.source == 1234u);
        CHECK(a.ns == 4'000'000'000LL);
        hit_ids.insert(a.target);
    }
    CHECK(hit_ids == std::set<uint32_t>{70, 71, 72});  // the nearest two
    CHECK(b.r.fake.damages.empty());
    REQUIRE(b.r.fake.spawns.size() == 1u);  // the effect, ahead of the wolf's head, toward the foe
    const auto& fx = b.r.fake.spawns[0];
    CHECK(guid_text(fx.guid) == kFrostFx);
    CHECK(fx.x == doctest::Approx(0.0).epsilon(0.01));
    CHECK(fx.z > 7.3);
    CHECK(fx.z < 9.0);
    CHECK(fx.y > 10.3);
    CHECK(fx.facing);
    CHECK(fx.yaw == doctest::Approx(0.0f));
    b.seconds(5);
    b.bite();
    CHECK(b.r.fake.spawns.size() == 1u);  // it rests
}

TEST_CASE("ability: a fire or poison breath shares 60 % of the bite between the foes it reaches") {
    for (const auto& [kind, fx, secs] : {std::tuple{"crimson_snake", kFireFx, 5u}, std::tuple{"golden_snake", kPoisonFx, 6u}}) {
        CAPTURE(kind);
        AbilityRig one(kind);
        one.r.fake.spawns.clear();
        one.bite(70, -100);
        REQUIRE(one.r.fake.spawns.size() == 1u);
        CHECK(guid_text(one.r.fake.spawns[0].guid) == fx);
        for (int i = 0; i < 9; ++i) one.seconds(1);
        REQUIRE(one.r.fake.damages.size() == secs);
        for (const auto& d : one.r.fake.damages) CHECK(d == Dealt{1234, 70, static_cast<int>(60 / secs)});

        AbilityRig two(kind);
        creature(two, 71, 2, 10, kSkeletonFoe);
        two.bite(70, -100);
        for (int i = 0; i < 9; ++i) two.seconds(1);
        REQUIRE(two.r.fake.damages.size() == 2 * secs);
        int first = 0, second = 0;
        for (const auto& [from, to, amount] : two.r.fake.damages) (to == 70 ? first : second) += amount;
        CHECK(first == 30);
        CHECK(second == 30);
    }
}

TEST_CASE("ability: a species_extra.lua entry's own breath is what its beast breathes") {
    BeastRig b({{"abilities", "1"}});
    extra_species(b, "return {\n" + entry("troll", "Troll", kTrollTemplate, kTrollGraph, ", breath = { \"fire\", 1.2, 1.5 }") + "}\n");
    b.reply("beastmaster.give troll");
    b.reply("beastmaster.loyalty 1 2");
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call 1").find("comes") != std::string::npos);
    creature(b, 70, 0, 10, kSkeletonFoe);
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = b.r.fake.attrs[{70, EMF_ATTR_MAX_HEALTH}] = 1000;
    b.seconds(1);
    b.r.fake.spawns.clear();
    deliver(b.r.fake, "HitEvent", hit(1234, 70, -100));
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    REQUIRE(b.r.fake.spawns.size() == 1u);
    CHECK(guid_text(b.r.fake.spawns[0].guid) == kFireFx);
}

TEST_CASE("ability: a species_extra.lua beast has the ability of the beast it is like, also on a graph of its own") {
    BeastRig b({{"abilities", "1"}});
    const auto like = [](const char* id, const char* what, const std::string& more) {
        return "\t{ id = \"" + std::string(id) + "\", name = \"" + id + "\", template = \"" + kTrollTemplate + "\", like = \"" + what + "\"" + more + " },\n";
    };
    const std::string own = ", graph = \"" + std::string(kOgreGraph) + "\"";
    extra_species(b, "return {\n" + like("w", "wolf", own) + like("f", "frost_wolf", "") + like("ff", "f", own) +
                         like("t", "sabretooth", own + ", tank = true") + like("bb", "bear", own) +
                         like("r", "wolf", own + ", ability = \"rend\", tank = true") + like("rr", "r", "") +
                         like("p", "r", ", breath = { \"poison\", 1, 1 }") + "}\n");
    const std::pair<const char*, const char*> want[] = {{"w", "Hamstring"}, {"f", "Frost Breath"}, {"ff", "Frost Breath"},
        {"t", "Sunder"}, {"bb", "Sunder"}, {"r", "Rend"}, {"rr", "Rend"}, {"p", "Poison Breath"}};
    for (const auto& w : want) b.reply(std::string("beastmaster.give ") + w.first);
    REQUIRE(b.reply("beastmaster.as #1 open") == "Opened the Beasts window.");
    for (const auto& [id, name] : want) {
        CAPTURE(id);
        click(b, "tab.stable");
        click(b, "beast." + std::string(id));
        CHECK(shows(shown(b), std::string("Ability: ") + name));
    }
}

TEST_CASE("ability: a breath works without its effect, and a killed foe ends its own share only") {
    AbilityRig b("crimson_snake");
    creature(b, 71, 2, 10, kSkeletonFoe);
    b.spawnable(0);
    b.bite(70, -100);
    b.seconds(2);
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;
    b.clear();
    b.seconds(1);
    b.seconds(1);
    REQUIRE(!b.r.fake.damages.empty());
    for (const auto& [from, to, amount] : b.r.fake.damages) CHECK(to == 71u);
}

// A line of the card holds about 40 letters; a longer one runs over its label.
TEST_CASE("ability: every ability's line fits the card, also before its loyalty") {
    std::ifstream f(std::string(EMF_SOURCE_DIR) + "/mods/beastmaster/abilities.lua");
    REQUIRE(f);
    int n = 0;
    for (std::string line; std::getline(f, line);) {
        for (size_t m; (m = line.find("mark(\"")) != std::string::npos;) line.erase(m, 5);  // marked for translators
        const auto name = line.find("{ name = \""), text = line.find("text = \"");
        if (name == std::string::npos || text == std::string::npos) continue;
        const std::string who = line.substr(name + 10, line.find('"', name + 10) - name - 10);
        const std::string says = line.substr(text + 8, line.find('"', text + 8) - text - 8);
        CAPTURE(says);
        CHECK(who.size() + says.size() + 3 <= 40);
        CHECK((who + ", from loyalty 2").size() <= 40);
        ++n;
    }
    CHECK(n == 8);
}

// --- breeding (1.30.0): two beasts of one family at a Breeding Den ------------------------------------------------------
namespace {
constexpr const char* kAcc = "0x00000000000000aa";
// Rex and Luna, wolves at loyalty 5 (100 points), Tusk a boar at loyalty 5, Pip a wolf at loyalty 1
const std::string kBreeders = std::string("b ") + kAcc + " wolf 0 0 Rex\nb " + kAcc + " wolf 0 0 Luna the Grey\nb " + kAcc +
    " boar 0 0 Tusk\nb " + kAcc + " wolf 0 0 Pip\ny " + kAcc + " 100 Rex\ny " + kAcc + " 100 Luna the Grey\ny " + kAcc +
    " 100 Tusk\nn " + kAcc + " fierce brave,hunter 0 Rex\nn " + kAcc + " fierce brave,hunter 0 Luna the Grey\ns 1\n";
void den(BeastRig& b, uint32_t id, double x, double z) {
    flame_altar(b, 900, 0, 0);
    stable_prop(b, id, x, 10, z, kDenModel);
}
struct BreedRig : CareRig {
    explicit BreedRig(const std::string& more = "", std::map<std::string, std::string> more_settings = {})
        : CareRig([&] {
              std::map<std::string, std::string> s = {{"happiness", "1"}, {"armour", "1"}, {"breeding", "1"},
                                                      {"breeding_hours", "24"}, {"growing_hours", "48"}};
              for (auto& [k, v] : more_settings) s[k] = v;
              return s;
          }()) {
        write(data, kBreeders + more);
        r.fake.session = 2;
        fire_load(1);
        set_daytime(r.fake, hour);
        seconds(1);
    }
    double hour = 8;
    void hours(int n) {  // game hours pass, four at a time
        for (; n > 0; n -= 4) {
            hour = std::fmod(hour + (n < 4 ? n : 4), 24.0);
            set_daytime(r.fake, hour);
            seconds(1.1);
        }
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
    }
    void pair() {
        CHECK(says(reply("beastmaster.pair Rex with Luna the Grey"), "You look for treats"));
        paid(kLeanMeat, 3);
        paid(kLeanMeat, 3);
        REQUIRE(noted("Rex and Luna the Grey are paired: a young one in 24 game hours."));
    }
};
}  // namespace

TEST_CASE("breeding: who can pair: a Den near, one family, loyalty 5, at home and free") {
    BreedRig b;
    CHECK(says(b.reply("beastmaster.pair Rex with Luna the Grey"), "No Breeding Den in this world yet"));
    den(b, 970, 10, 0);
    b.seconds(32);
    CHECK(says(b.reply("beastmaster.pair Rex with Tusk"), "not of one family"));
    CHECK(says(b.reply("beastmaster.pair Rex with Pip"), "Pip needs loyalty 5 or more"));
    CHECK(says(b.reply("beastmaster.pair Rex with Rex"), "It takes two beasts"));
    CHECK(says(b.reply("beastmaster.pair Rex with Nobody"), "Say which two"));
    CHECK(b.r.fake.takes.empty());
    CHECK(says(b.reply("beastmaster.pair"), "None of your beasts is paired or young"));
}

TEST_CASE("breeding: six treats, 24 game hours, then a young one that grows for 48 and starts at loyalty 2; its parents rest") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    CHECK(says(b.saved(), std::string("e ") + kAcc + " 24.00 10.0,10.0,0.0 3 Rex Luna the Grey"));
    CHECK(says(b.saved(), "d 10.0 10.0 0.0"));
    CHECK(says(b.reply("beastmaster.call Rex"), "Rex is paired with Luna the Grey"));
    CHECK(says(b.reply("beastmaster.train Rex"), "end the pair first"));
    CHECK(says(b.reply("beastmaster.pair Rex with Luna the Grey"), "end the pair first"));
    b.hours(20);
    CHECK(says(b.reply("beastmaster.pair"), "a young one in 4 game hours"));
    CHECK_FALSE(says(b.saved(), "wolf 0 0 Wolf"));
    b.hours(4);
    CHECK(b.noted("Rex and Luna the Grey have a young one: Wolf"));
    CHECK_FALSE(b.noted("New in your journal"));  // a wolf of wolves
    const std::string s = b.saved();
    CAPTURE(s);
    CHECK(says(s, std::string("w ") + kAcc + " 48.00 10.0,10.0,0.0 Wolf"));
    CHECK(says(s, std::string("f ") + kAcc + " wolf:Rex,wolf:Luna%20the%20Grey Wolf"));
    CHECK(says(s, std::string("j ") + kAcc + " 72.00 Rex"));
    CHECK(says(s, std::string("p ") + kAcc + " b " + kAcc + " Wolf"));
    CHECK(says(s, std::string("n ") + kAcc));
    CHECK_FALSE(says(s, "\ne "));
    CHECK(says(b.reply("beastmaster.call Wolf"), "Wolf is young: it is grown in 48 game hours"));
    CHECK(says(b.reply("beastmaster.pair Rex with Luna the Grey"), "Rex rests from pairing: again in 72 game hours"));
    b.hours(44);
    CHECK(says(b.reply("beastmaster.pair"), "Wolf is young: grown in 4 game hours"));
    b.hours(4);
    b.seconds(10);  // after the news of its birth was read
    CHECK(b.noted("Wolf is grown: loyalty 2."));
    CHECK(says(b.saved(), std::string("y ") + kAcc + " 10 Wolf"));
    CHECK_FALSE(says(b.saved(), std::string("w ") + kAcc));
    CHECK(says(b.saved(), std::string("f ") + kAcc));  // who its parents were stays
    b.hours(24);
    CHECK_FALSE(says(b.saved(), std::string("j ") + kAcc));
}

TEST_CASE("breeding: with milestones the parents rest shorter") {
    BreedRig b(std::string("ms ") + kAcc + " bloodline,breeder\n");
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    b.hours(24);
    CHECK(b.noted("Rex and Luna the Grey have a young one: Wolf"));
    CHECK(says(b.saved(), std::string("j ") + kAcc + " 48.00 Rex"));
}

TEST_CASE("welcome: the news name a pair with its hours, or that its young one waits for a place") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    CHECK(b.reply("beastmaster.news") == "At home: Rex and Luna the Grey have a young one in 24 game hours.");
}

TEST_CASE("welcome: finds are in the news; of many young ones and beasts in training three are named, the soonest first") {
    BeastRig b({{"welcome", "1"}});
    std::string text = "s 1\nq 300.0 10.0 0.0 -\nb 0x00000000000000aa wolf 0 0 Finn\no 0x00000000000000aa 2 Finn\n";
    const char* young[] = {"A", "B", "C", "D", "E"};
    for (int i = 0; i < 5; ++i)
        text += std::string("b 0x00000000000000aa wolf 0 0 ") + young[i] + "\nw 0x00000000000000aa " +
                std::to_string(50 - 10 * i) + ".00 - " + young[i] + "\n";
    for (const char* n : {"T1", "T2", "T3", "T4"})
        text += std::string("b 0x00000000000000aa wolf 0 0 ") + n + "\ng 0x00000000000000aa 0.1000 300.0,10.0,0.0 " + n + "\n";
    write(b.data, text);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(17);
    CHECK(noted(b, "Welcome back. At home: one of your beasts has finds for you at the Large Stable; E is grown in 10 game hours; "
                   "D is grown in 20 game hours; C is grown in 30 game hours; 2 more at the Breeding Den; "
                   "T1, T2, T3 and 1 more are training."));
}

TEST_CASE("breeding: nothing passes while the owner is away, and a clock set far ahead counts nothing") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    set_daytime(b.r.fake, 7.0);  // 23 h ahead of 8: a clock set
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.pair"), "a young one in 24 game hours"));
    b.hour = 7;
    b.r.fake.components.erase({ecs::PlayerState::kHash, 1});
    b.seconds(2);
    b.hours(12);
    component<ecs::PlayerState>(b.r.fake, 1);
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.pair"), "a young one in 24 game hours"));
}

TEST_CASE("breeding: a pair and a young one load back, with names of several words and the grandparents") {
    BreedRig b(std::string("e ") + kAcc + " 5.50 300.0,10.0,0.0 3 Rex Luna the Grey\nd 300.0 10.0 0.0 -\nw " + kAcc +
               " 12.00 300.0,10.0,0.0 Pip\nj " + kAcc + " 9.00 Tusk\nf " + kAcc +
               " wolf:Old%20One(wolf:A,white_wolf:B),wolf:C Pip\n");
    CHECK(says(b.reply("beastmaster.pair"), "Rex and Luna the Grey are paired at 300, 10, 0: a young one in 6 game hours"));
    CHECK(says(b.reply("beastmaster.pair"), "Pip is young: grown in 12 game hours"));
    b.reply("beastmaster.rename Rex King");
    const std::string s = b.saved();
    CAPTURE(s);
    CHECK(says(s, "5.50 300.0,10.0,0.0 4 King Luna the Grey"));
    CHECK(says(s, "wolf:Old%20One(wolf:A,white_wolf:B),wolf:C Pip"));
    CHECK(says(s, "9.00 Tusk"));
}

TEST_CASE("breeding: with too few treats nothing begins, and what was paid comes back") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    b.reply("beastmaster.pair Rex with Luna the Grey");
    b.paid(kLeanMeat, 3);
    const size_t gives = b.r.fake.gives.size();
    b.paid(kLeanMeat, 3, false);
    CHECK(b.noted("You need 3 Lean Meat in your bag."));
    REQUIRE(b.r.fake.gives.size() == gives + 1);
    CHECK(b.r.fake.gives.back().count == 3u);
    CHECK_FALSE(says(b.saved(), "\ne "));
    b.reply("beastmaster.pair Rex with Luna the Grey");  // asked again: not stuck
    b.paid(kLeanMeat, 3, false);
    CHECK(b.r.fake.gives.size() == gives + 1);
    b.pair();
}

TEST_CASE("breeding: a full stable makes the young one wait; one let go ends the pair; a Den taken down too") {
    BreedRig b("", {{"collection_max", "5"}});
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    b.reply("beastmaster.give rat");
    b.hours(24);
    CHECK(b.noted("Rex and Luna the Grey's young one waits: your stable is full. Release a beast to make room."));
    CHECK_FALSE(says(b.saved(), "wolf 0 0 Wolf"));
    b.reply("beastmaster.release Rat");
    b.reply("beastmaster.release Rat");
    b.seconds(2);
    CHECK(says(b.saved(), "wolf 0 0 Wolf"));

    BreedRig c;
    den(c, 970, 10, 0);
    c.seconds(32);
    c.pair();
    c.reply("beastmaster.release Rex");
    c.reply("beastmaster.release Rex");
    c.seconds(2);
    CHECK(says(c.reply("beastmaster.pair"), "None of your beasts is paired"));

    BreedRig d;
    den(d, 970, 10, 0);
    d.seconds(32);
    d.pair();
    remove_entity(d.r.fake, 970);
    d.seconds(100);
    CHECK(d.noted("The Breeding Den is gone: Rex and Luna the Grey went back to the stable, and you get their treats back."));
    CHECK_FALSE(says(d.saved(), "\ne "));
}

TEST_CASE("breeding: a pair goes to a Den that is there, not to a nearer one that is missing; to that only when it is the only one") {
    for (const bool other : {true, false}) {
        CAPTURE(other);
        BreedRig b;
        den(b, 970, 4, 0);
        if (other) den(b, 971, 12, 0);
        b.seconds(100);
        REQUIRE(says(b.saved(), "d 4.0 10.0 0.0"));
        REQUIRE(says(b.reply("beastmaster.stable list"), "Breeding Den at 4, 10, 0"));
        remove_entity(b.r.fake, 970);
        int s = 0;
        while (says(b.reply("beastmaster.stable list"), "Breeding Den at 4, 10, 0") && s < 60) b.seconds(1), ++s;
        REQUIRE(s < 60);
        b.seconds(3);  // missing, not given up yet
        REQUIRE(says(b.saved(), "d 4.0 10.0 0.0"));
        b.pair();
        CHECK(says(b.saved(), std::string("e ") + kAcc + (other ? " 24.00 12.0,10.0,0.0" : " 24.00 4.0,10.0,0.0")));
    }
}

TEST_CASE("breeding: a pair's treats come back when its Den is taken down, once; not when its player parts it") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    size_t gives = b.r.fake.gives.size();
    REQUIRE(says(b.reply("beastmaster.part Rex"), "not paired any more"));
    b.seconds(30);
    CHECK(b.r.fake.gives.size() == gives);
    b.pair();
    gives = b.r.fake.gives.size();
    remove_entity(b.r.fake, 970);
    b.seconds(100);
    REQUIRE(b.r.fake.gives.size() == gives + 1);
    CHECK(b.r.fake.gives.back().player == 1u);
    CHECK(b.r.fake.gives.back().item == kLeanMeat);
    CHECK(b.r.fake.gives.back().count == 6u);
    CHECK_FALSE(says(b.saved(), "\nbt "));
    b.r.fake.session = 3;
    fire_load(1);
    b.seconds(60);
    CHECK(b.r.fake.gives.size() == gives + 1);
}

TEST_CASE("breeding: the treats of a pair whose player is away are kept with the world and given when they come") {
    CareRig b({{"breeding", "1"}});
    const std::string who = "0x00000000000000cc";
    write(b.data, "b " + who + " wolf 0 0 Rex\nb " + who + " white_wolf 0 0 Luna\nd 10.0 10.0 0.0 -\ne " + who +
                      " 20.00 10.0,10.0,0.0 3 Rex Luna\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(85);  // player 1, 10 m from it, sees no Den there: 45 s to load, 30 s unseen
    CHECK(says(b.saved(), "bt " + who + " wolf 3"));
    CHECK(says(b.saved(), "bt " + who + " white_wolf 3"));
    CHECK_FALSE(says(b.saved(), "\ne "));
    CHECK(b.r.fake.gives.empty());
    b.r.fake.session = 3;  // the world is loaded again meanwhile
    fire_load(1);
    b.seconds(20);
    CHECK(says(b.saved(), "bt " + who + " wolf 3"));
    add_player(b.r.fake, 3, 0xCC, 5, 10, 0);
    component<ecs::Level>(b.r.fake, 3).dataStorage[0] = 10;
    add_entity(b.r.fake, 3);
    b.r.fake.give_fails.insert(3);
    b.seconds(5);
    CHECK(b.r.fake.gives.empty());
    b.seconds(20);  // the game refuses: still owed
    CHECK(says(b.saved(), "bt " + who + " wolf 3"));
    b.r.fake.give_fails.clear();
    b.seconds(35);  // refused three times: the next try is 30 s after the last
    uint32_t count = 0;
    for (const auto& g : b.r.fake.gives) {
        CHECK(g.player == 3u);
        CHECK(g.item == kLeanMeat);
        count += g.count;
    }
    CHECK(count == 6u);
    CHECK_FALSE(says(b.saved(), "bt "));
    int heard = 0;
    for (const auto& [player, text] : b.r.fake.tells)
        heard += player == 3 && text == "While you were away: The Breeding Den is gone: Rex and Luna went back to the stable, and you get their treats back.";
    CHECK(heard == 1);
}

TEST_CASE("breeding: the pair shows up at the Den; the young one is half size there and gets bigger in steps") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    homes_ready(b, 9);
    b.pair();
    b.seconds(3);
    CHECK(b.r.fake.spawns.size() == 2u);  // both, at the Den; the others have no Large Stable
    b.hours(24);
    b.seconds(3);
    const auto scale_of_last = [&] { return scale_given(b.r.fake.spawns.back()); };
    CHECK(b.r.fake.spawns.size() == 3u);
    CHECK(scale_of_last() == doctest::Approx(0.5));
    b.hours(24);
    b.seconds(3);
    CHECK(scale_of_last() == doctest::Approx(0.75));
}

TEST_CASE("breeding: a young one has a body of its own until it is grown; without the pack that has it, a small one of its kind") {
    const std::string young = "2a1ff4a4-f1c7-4fab-88a6-5461806c9151";  // the wilds pack's young wolf
    const auto last = [](BeastRig& b) {
        const auto& s = b.r.fake.spawns.back();
        return std::vector<uint8_t>(s.guid, s.guid + 16);
    };
    for (const bool pack : {true, false}) {
        CAPTURE(pack);
        BreedRig b(std::string("w ") + kAcc + " 5.00 10.0,10.0,0.0 Pip\nd 10.0 10.0 0.0 -\n");
        if (!pack) b.r.fake.missing_templates.insert(guid_bytes(young));
        den(b, 970, 10, 0);
        homes_ready(b, 9);
        b.seconds(35);
        REQUIRE_FALSE(b.r.fake.spawns.empty());
        CHECK((last(b) == guid_bytes(young)) == pack);
        CHECK(scale_given(b.r.fake.spawns.back()) == doctest::Approx(0.87));
    }
}

TEST_CASE("origin: the card says who tamed or bred a beast; one from an older save says nothing") {
    const std::pair<const char*, const char*> cases[] = {
        {"t 0x00000000000000aa", "Origin: Tamed by you"}, {"b 0x00000000000000aa", "Origin: Bred by you"},
        {"t 0x00000000000000bb", "Origin: A gift, tamed by a friend"}, {"b 0x00000000000000bb", "Origin: A gift, bred by a friend"},
        {"", ""}, {"x 0x00000000000000aa", ""}};
    for (const auto& [line, text] : cases) {
        CAPTURE(line);
        BreedRig b(*line ? std::string("p ") + kAcc + " " + line + " Rex\n" : std::string());
        at_stable(b);
        press(b, kE);
        click(b, "beast.Rex");
        if (*text) CHECK(shows(shown(b), text));
        else CHECK_FALSE(shows(shown(b), "Origin"));
    }
}

TEST_CASE("breeding: the window pairs in two clicks, parts in two, and shows a young one's parents") {
    BreedRig b(std::string("f ") + kAcc + " wolf:Old%20One,wolf:Mira Rex\n");
    at_stable(b);
    press(b, kE);
    click(b, "beast.Rex");
    CHECK(row_at(shown(b), "pair") == -1);  // no Den in the world
    CHECK(shows(shown(b), "Parents: Old One and Mira"));
    den(b, 970, 10, 0);
    b.seconds(32);
    click(b, "beast.Rex");
    REQUIRE(row_at(shown(b), "pair") != -1);
    click(b, "pair");
    CHECK(row_at(shown(b), "pair.with.Luna the Grey") != -1);
    CHECK(row_at(shown(b), "pair.with.Tusk") == -1);
    CHECK(row_at(shown(b), "pair.with.Pip") == -1);
    click(b, "pair.cancel");
    CHECK(row_at(shown(b), "pair.with.Luna the Grey") == -1);
    click(b, "pair");
    click(b, "pair.with.Luna the Grey");
    b.paid(kLeanMeat, 3);
    b.paid(kLeanMeat, 3);
    b.seconds(2);
    CHECK(shows(shown(b), "Paired, 24 h, at the Breeding Den"));
    CHECK_FALSE(shows(shown(b), "You look for treats"));
    click(b, "part");
    CHECK(shows(shown(b), "Click End pair again"));
    click(b, "part");
    CHECK(shows(shown(b), "Rex and Luna the Grey are not paired any more"));
    click(b, "tab.stable");
    click(b, "beast.Pip");
    CHECK((flags_at(shown(b), "pair") & EMF_UI_DISABLED) != 0u);
}

TEST_CASE("breeding: what is inherited: kinds half and half, 1 in 12 a bred coat, 1 in 20 another coat, natures 7 in 10 from a parent, quirks 1 in 2") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
        "emf.command('breedtest', '', function()\n"
        "  local br = require('breeding')\n"
        "  local nature = require('nature')\n"
        "  math.randomseed(7)\n"
        "  local a = { species = 'white_wolf', name = 'A', nature = 'fierce', quirks = { 'brave', 'lazy' } }\n"
        "  local c = { species = 'black_wolf', name = 'C', nature = 'fierce', quirks = { 'timid', 'hunter' } }\n"
        "  local n, white, black, other, fierce, brave, bad, bred = 20000, 0, 0, 0, 0, 0, 0, 0\n"
        "  for _ = 1, n do\n"
        "    local y = br.inherit(a, c)\n"
        "    if y.species == 'white_wolf' then white = white + 1 elseif y.species == 'black_wolf' then black = black + 1\n"
        "    elseif y.species == 'frost_wolf' then bred = bred + 1\n"
        "    else other = other + 1; if br.family(y.species) ~= 'wolf' then bad = bad + 1 end end\n"
        "    if y.nature == 'fierce' then fierce = fierce + 1 end\n"
        "    local about = {}\n"
        "    if #y.quirks > 2 then bad = bad + 1 end\n"
        "    for _, q in ipairs(y.quirks) do\n"
        "      local k = nature.find_quirk(q)\n"
        "      if about[k.about] then bad = bad + 1 end\n"
        "      about[k.about] = true\n"
        "      if q == 'brave' then brave = brave + 1 end\n"
        "    end\n"
        "  end\n"
        "  for _ = 1, 3000 do  -- one coat, or two animals of one plain coat: never a bred one\n"
        "    if br.inherit(a, a).species == 'frost_wolf' then bad = bad + 1 end\n"
        "    local cub = br.inherit({ species = 'lion', name = 'L' }, { species = 'lioness', name = 'M' }).species\n"
        "    if br.family(cub) ~= 'lion' or cub:find('silver') then bad = bad + 1 end\n"
        "  end\n"
        "  if br.family('silver_lioness') ~= 'lion' or br.family('bear') ~= br.family('snow_bear') then bad = bad + 1 end\n"
        "  if math.abs(bred / n - 1 / 12) > 0.01 then bad = bad + 1000 end\n"
        "  emf.reply(string.format('w %.2f b %.2f o %.3f f %.2f br %.2f bad %d', white / n, black / n, other / n, fierce / n, brave / n, bad))\n"
        "end)\n");
    int white = 0, black = 0, other = 0, fierce = 0, brave = 0, bad = -1;
    const std::string s = b.reply("beastmaster.breedtest");
    CAPTURE(s);
    REQUIRE(std::sscanf(s.c_str(), "w 0.%d b 0.%d o 0.%d f 0.%d br 0.%d bad %d", &white, &black, &other, &fierce, &brave, &bad) == 6);
    CHECK(bad == 0);
    CHECK(std::abs(white - 44) <= 2);
    CHECK(std::abs(black - 44) <= 2);
    CHECK(std::abs(other - 46) <= 7);
    CHECK(std::abs(fierce - 73) <= 2);  // 0.7 + 0.3 / 9
    CHECK(std::abs(brave - 50) <= 2);
}

TEST_CASE("forecast: the chances told are what births come to: kinds, natures and quirks of many simulated ones") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
        "emf.command('forecasttest', '', function()\n"
        "  local br, forecast = require('breeding'), require('forecast')\n"
        "  math.randomseed(11)\n"
        "  local function beast(kind, nat, ...) return { species = kind, nature = nat, quirks = { ... } } end\n"
        "  local twos = {\n"
        "    { beast('white_wolf', 'fierce', 'brave', 'lazy'), beast('black_wolf', 'calm', 'timid', 'hunter') },\n"
        "    { beast('stormcrest', 'swift', 'brave', 'hunter'), beast('white_wolf', 'swift', 'brave', 'hunter') },\n"
        "    { beast('lion', 'loyal', 'quick_learner', 'glutton'), beast('lioness', 'sturdy', 'lazy', 'hardy') },\n"
        "    { beast('frost_wolf', 'curious'), beast('wolf', nil, 'night_eyed') },\n"
        "    { beast('silver_lion'), beast('sunmane') },\n"
        "    { beast('boar', 'calm', 'timid', 'glutton'), beast('boar', 'calm') },\n"
        "  }\n"
        "  local n, off, bad = 20000, 0, ''\n"
        "  for i, two in ipairs(twos) do\n"
        "    local f = forecast.of(two[1], two[2])\n"
        "    local seen = { kinds = {}, natures = {}, quirks = {} }\n"
        "    local none = 0\n"
        "    local function count(what, id) seen[what][id] = (seen[what][id] or 0) + 1 / n end\n"
        "    for _ = 1, n do\n"
        "      local y = br.inherit(two[1], two[2])\n"
        "      count('kinds', y.species) count('natures', y.nature)\n"
        "      for _, q in ipairs(y.quirks) do count('quirks', q) end\n"
        "      if #y.quirks == 0 then none = none + 1 / n end\n"
        "    end\n"
        "    for what, by in pairs(seen) do\n"
        "      local sum = 0\n"
        "      for id in pairs(by) do if not f[what][id] then bad = bad .. i .. ' not told: ' .. id .. '; ' end end\n"
        "      for id, p in pairs(f[what]) do\n"
        "        sum = sum + p\n"
        "        off = math.max(off, math.abs(p - (by[id] or 0)))\n"
        "        if not by[id] then bad = bad .. i .. ' never born: ' .. id .. '; ' end\n"
        "      end\n"
        "      if what ~= 'quirks' and math.abs(sum - 1) > 1e-9 then bad = bad .. i .. ' ' .. what .. ' sum ' .. sum .. '; ' end\n"
        "    end\n"
        "    off = math.max(off, math.abs(none - f.no_quirk))\n"
        "  end\n"
        "  emf.reply(string.format('%s, bad %s', off < 0.015 and 'near' or 'off by ' .. off, bad == '' and 'none' or bad))\n"
        "end)\n"
        "emf.command('longesttip', '', function()\n"
        "  local br, forecast, list = require('breeding'), require('forecast'), require('species').list\n"
        "  local longest = 0\n"
        "  for _, x in ipairs(list) do for _, y in ipairs(list) do\n"
        "    if not x.carrier and br.family(x.id) == br.family(y.id) then\n"
        "      longest = math.max(longest, #forecast.tip(require('words').speaker(), { species = x.id, nature = 'stubborn', quirks = { 'quick_learner', 'night_eyed' } },\n"
        "        { species = y.id, nature = 'skittish', quirks = { 'glutton', 'timid' } }))\n"
        "    end\n"
        "  end end\n"
        "  emf.reply(tostring(longest))\n"
        "end)\n");
    CHECK(b.reply("beastmaster.forecasttest") == "near, bad none");
    const int longest = std::atoi(b.reply("beastmaster.longesttip").c_str());
    CHECK(longest > 200);
    CHECK(longest <= 400);  // a tooltip is 512 bytes at most, the partner's own line stands before it
}

TEST_CASE("forecast: /beastmaster pair ... odds tells what a young one can be, takes nothing, and says why not now") {
    BreedRig b(std::string("b ") + kAcc + " white_wolf 0 0 Snow\nb " + kAcc + " stormcrest 0 0 Storm\nb " + kAcc +
               " wolf 0 0 Lucky Odds\ny " + kAcc + " 100 Snow\ny " + kAcc + " 100 Lucky Odds\nn " + kAcc +
               " calm lazy 0 Snow\nn " + kAcc + " fierce - 0 Lucky Odds\nn " + kAcc + " fierce - 0 Storm\n", {{"natures", "1"}});
    std::string s = b.reply("beastmaster.pair Rex with Luna the Grey odds");  // no Den needed to ask
    CAPTURE(s);
    CHECK(says(s, "A young one of Rex and Luna the Grey can be:"));
    CHECK(says(s, "Kind: Wolf 100 %"));
    CHECK(says(s, "Nature: Fierce 73 %, another 27 %"));
    CHECK(says(s, "Quirks: Brave 75 %, Hunter 75 %, none 6 %"));
    CHECK_FALSE(says(s, "Not now"));
    s = b.reply("beastmaster.pair Rex Snow ODDS");
    CHECK(says(s, "Kind: Wolf 44 %, White wolf 44 %, another coat 5 % (Black wolf, Red wolf)"));
    CHECK(says(s, "Only born, never met in the wild: Frost wolf 8 %"));
    CHECK(says(s, "Nature: Fierce 38 %, Calm 38 %, another 23 %"));
    s = b.reply("beastmaster.pair Storm with Snow odds");
    CHECK(says(s, "A legend is never born: from Stormcrest it is a wolf."));
    CHECK(says(s, "Not now: Storm needs loyalty 5 or more: fight together, or train it."));
    s = b.reply("beastmaster.pair Storm with Lucky Odds odds");
    CHECK(says(s, "Quirks: none (its parents have none)"));
    CHECK(says(b.reply("beastmaster.pair Rex with Tusk odds"), "not of one family"));
    CHECK(says(b.reply("beastmaster.pair Rex with Rex odds"), "It takes two beasts"));
    CHECK(says(b.reply("beastmaster.pair Rex with odds"), "Say which two"));
    CHECK(says(b.reply("beastmaster.pair Rex with Lucky Odds"), "No Breeding Den in this world yet"));  // its name, no question
    CHECK(b.r.fake.takes.empty());
}

TEST_CASE("forecast: with natures off it tells the kinds alone") {
    BreedRig b("", {{"natures", "0"}});
    const std::string s = b.reply("beastmaster.pair Rex with Luna the Grey odds");
    CHECK(says(s, "Kind: Wolf 100 %"));
    CHECK_FALSE(says(s, "Nature:"));
    CHECK_FALSE(says(s, "Quirks:"));
}

TEST_CASE("forecast: the window's partners tell it when pointed at") {
    BreedRig b("", {{"natures", "1"}});
    at_stable(b);
    press(b, kE);
    den(b, 970, 10, 0);
    b.seconds(32);
    click(b, "beast.Rex");
    click(b, "pair");
    CHECK(shows(shown(b), "Pick a partner for Rex: point at one to see what their young one can be."));
    const int i = row_at(shown(b), "pair.with.Luna the Grey");
    REQUIRE(i != -1);
    const std::string tip = shown(b).tips[static_cast<size_t>(i)];
    CAPTURE(tip);
    CHECK(tip.rfind("Luna the Grey, wolf, loyalty 5 (Fierce, Brave and Hunter)\nTheir young one can be:\nKind: Wolf 100 %\n", 0) == 0);
    CHECK(says(tip, "Quirks: Brave 75 %, Hunter 75 %, none 6 %"));
}

TEST_CASE("forecast: a joined player gets it as far as one message has room; a full stable of partners keeps the window whole") {
    int beasts = 0;
    SUBCASE("a full stable") { beasts = 16; }
    SUBCASE("eight") { beasts = 8; }
    LookRig b(true, {{"breeding", "1"}, {"natures", "1"}, {"happiness", "1"}, {"armour", "1"}, {"collection_max", "16"}});
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    std::string data = "b 0x00000000000000aa wolf 0 0 Fang\na 0x00000000000000aa Fang\n";
    const std::string bb = " 0x00000000000000bb ";
    for (int i = 0; i < beasts; ++i) {
        const std::string name = "Bartholomew-the-" + std::to_string(1000 + i);
        data += "b" + bb + (i % 2 ? "white_wolf" : "stormcrest") + " 0 0 " + name + "\ny" + bb + "100 " + name + "\nn" + bb +
                (i % 2 ? "stubborn quick_learner,timid 0 " : "skittish night_eyed,glutton 0 ") + name + "\n";
    }
    write(b.data, data + "s 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    at_stable(b);
    den(b, 970, 10, 0);
    b.seconds(32);
    Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 2, 960, o.user);
    relay_down(b, 2);
    b.look("ev click beast.Bartholomew-the-1000");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    b.look("ev click pair");
    relay_up(b, 2, 0xBB);
    const auto sent = wins(sent_to(b, 2));
    REQUIRE(sent.size() == 1u);
    CHECK(sent[0].size() <= 16384u);
    CHECK(kiln_has(sent[0], "\"model\":"));
    CHECK(kiln_has(sent[0], "pair.with.Bartholomew-the-" + std::to_string(999 + beasts)));
    if (beasts == 8) {  // all seven partners' on the card
        size_t told = 0;
        for (size_t at = 0; (at = sent[0].find("Their young one can be:", at)) != std::string::npos; ++at) ++told;
        CHECK(told >= 7u);
    }
}

// ---- riding (1.31), off since 1.37.3 (riding.lua's M.ON): a Kiln mod seats the player; the rules are here ----
namespace {
// Beastmaster with a stand-in for Kiln's bridge: ride.begin and ride.end calls are kept, answered by `rides answer`, and
// ride.changed is told by `rides tell <entity> <state> [reason]`. `rides absent`: the C# mod is not there.
// Riding switched on, with the key setting it had.
struct RideRig : BeastRig {
    explicit RideRig(const std::map<std::string, std::string>& settings = {}, bool net = false, bool on = true)
        : BeastRig(settings, net) {
        if (on) {
            r.fake.settings["beastmaster.ride_key"] = "End";
            std::string m = slurp(folder + L"\\mod.json");
            m.insert(m.find("{\"key\": \"whistle_key\""), "{\"key\": \"ride_key\", \"type\": \"keybind\", \"default\": \"End\", \"label\": \"Ride\"},");
            write(folder + L"\\mod.json", m);
        }
        edit_main("local wild_mod = require(\"wild\")\n",
                  std::string(on ? "require(\"riding\").ON = true\n" : "") +
                  "RIDES = { log = {}, absent = false }\n"
                  "emf.libraries = {\n"
                  "  subscribe = function(name, v, fn, side) if name:find('ride%.changed') then RIDES.fn = fn; RIDES.sub = name .. ' ' .. side end return 1 end,\n"
                  "  call = function(world, name, v, value, cb)\n"
                  "    if RIDES.absent then return nil, 'unavailable' end\n"
                  "    if RIDES.busy then return nil, 'busy' end\n"
                  "    RIDES.cb = cb\n"
                  "    RIDES.log[#RIDES.log + 1] = string.format('%s %s %s %s %s', name:match('ride%.%a+'), tostring(value.entity), tostring(value.rider), tostring(value.height), tostring(value.strike))\n"
                  "    return true\n"
                  "  end,\n"
                  "}\n"
                  "emf.command(\"rides\", \"test\", function(w, a)\n"
                  "  if a[1] == 'absent' then RIDES.absent = true\n"
                  "  elseif a[1] == 'busy' then RIDES.busy = a[2] == 'on'\n"
                  "  elseif a[1] == 'answer' then RIDES.cb(w, a[2] == 'ok' and { ok = true } or { ok = false, error = 'no seat' })\n"
                  "  elseif a[1] == 'tell' then RIDES.fn(w, { entity = tonumber(a[2]), rider = tonumber(a[5]) or 1, state = a[3], reason = a[4] or '' })\n"
                  "  else emf.reply(tostring(RIDES.sub) .. '|' .. table.concat(RIDES.log, ';')) end\n"
                  "end)\n");
    }
    std::string rides(const std::string& what = "state") { return reply("beastmaster.rides " + what); }
    // Wolf (1234) out beside its owner at loyalty 3.
    void wolf() {
        wolf_out(*this);
        reply("beastmaster.loyalty Wolf 3");
        place(r.fake, 1234, 2, 10, 0);
        seconds(1);
    }
    void mounted() {
        wolf();
        reply("beastmaster.ride Wolf");
        rides("answer ok");
        rides("tell 1234 riding");
    }
};
}  // namespace

// ---- 1.37.0: a beast on a stroll follows an owner who went away ----
namespace {
constexpr int64_t kNextStroll = 123456789;  // the game's time of the next stroll: past while it strolls
ecs::DynamicEnemy01BehaviorState& ai_of(BeastRig& b, uint32_t id) { return live_of<ecs::DynamicEnemy01BehaviorState>(b, id); }
int state_of(BeastRig& b, uint32_t id) { return static_cast<int>(ai_of(b, id).state); }
int walker_of(BeastRig& b, uint32_t id) { return static_cast<int>(live_of<ecs::DynamicPathWalker>(b, id).state); }
// The beast walks a path on a stroll of its own, `m` metres from its owner.
void strolls_from(BeastRig& b, uint32_t id, double m) {
    follows_from(b, id, m, kStrollState);
    auto& ai = ai_of(b, id);
    ai.movementTargetIsValid = true;
    ai.nextAllowedRoamingTime.value = kNextStroll;
    ai.nextCheckGuardTime.value = kNextStroll;
    component<ecs::DynamicPathWalker>(b.r.fake, id).state = static_cast<ecs::PathWalkerState>(2);  // walking
}
// The wolf out for longer than a fight (or its call) counts as lately.
void stroller_out(BeastRig& b) {
    wolf_out(b, "calm");
    b.seconds(6);
}
}  // namespace

TEST_CASE("stroll: one more than 12 m from its owner ends as the game ends it, without a path, and no new one starts before the follow") {
    BeastRig b(kNatures);
    stroller_out(b);
    strolls_from(b, 1234, 11);
    b.seconds(1);
    CHECK(state_of(b, 1234) == kStrollState);
    CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == kNextStroll);
    strolls_from(b, 1234, 16);
    a_tenth(b);
    CHECK(state_of(b, 1234) == kIdleState);
    CHECK_FALSE(ai_of(b, 1234).movementTargetIsValid);
    CHECK(walker_of(b, 1234) == 15);
    CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == 0);
    CHECK(ai_of(b, 1234).nextCheckGuardTime.value == 0);
    SUBCASE("it follows: the time of its next stroll is the game's again") {
        ai_of(b, 1234).state = static_cast<emf::gen::enemy01::State>(kGuardState);
        a_tenth(b);
        CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == kNextStroll);
    }
    SUBCASE("the game set a time of its own: that one stays") {
        ai_of(b, 1234).nextAllowedRoamingTime.value = 77;
        ai_of(b, 1234).state = static_cast<emf::gen::enemy01::State>(kGuardState);
        a_tenth(b);
        CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == 77);
    }
    SUBCASE("no follow within 3 s: it may stroll again") {
        b.seconds(2);
        CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == 0);
        b.seconds(2);
        CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == kNextStroll);
        CHECK(state_of(b, 1234) == kIdleState);
    }
    SUBCASE("not ours any more: the time is back all the same") {
        component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
        b.reply("beastmaster.dismiss Wolf");
        b.seconds(2);
        CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == kNextStroll);
    }
}

TEST_CASE("stroll: ended once in 3 s, and after three that no follow came of not again until the beast has followed") {
    BeastRig b(kNatures);
    stroller_out(b);
    strolls_from(b, 1234, 20);
    a_tenth(b);
    for (int i = 0; i < 3; ++i) {
        CAPTURE(i);
        REQUIRE(state_of(b, 1234) == kIdleState);
        strolls_from(b, 1234, 20);
        b.seconds(1);
        CHECK(state_of(b, 1234) == kStrollState);
        if (i < 2) b.seconds(3);
    }
    b.seconds(10);
    CHECK(state_of(b, 1234) == kStrollState);
    CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == kNextStroll);
    follows_from(b, 1234, 20);
    a_tenth(b);
    strolls_from(b, 1234, 20);
    a_tenth(b);
    CHECK(state_of(b, 1234) == kIdleState);
}

TEST_CASE("stroll: a beast in a fight, asleep, standing or guarding something else is left as it is") {
    BeastRig b(kNatures);
    stroller_out(b);
    for (const uint8_t state : {uint8_t{25}, kCombatState, kIdleState}) {
        CAPTURE(state);
        strolls_from(b, 1234, 20);
        ai_of(b, 1234).state = static_cast<emf::gen::enemy01::State>(state);
        b.seconds(1);
        CHECK(state_of(b, 1234) == state);
        CHECK(ai_of(b, 1234).movementTargetIsValid);
        CHECK(ai_of(b, 1234).nextAllowedRoamingTime.value == kNextStroll);
    }
    strolls_from(b, 1234, 20);
    ai_of(b, 1234).guardEntityId.id = 999;  // another mod's waypoint
    a_tenth(b);
    CHECK(state_of(b, 1234) == kStrollState);
}

TEST_CASE("stroll: not within 5 s of a hit") {
    BeastRig b(kNatures);
    stroller_out(b);
    creature(b, 70, 0, 25, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 70));
    strolls_from(b, 1234, 20);
    b.seconds(3);
    CHECK(state_of(b, 1234) == kStrollState);
    b.seconds(3);
    CHECK(state_of(b, 1234) == kIdleState);
}

TEST_CASE("stroll: not on Stay or Guard, nor while an order sends it at a foe") {
    BeastRig b(kNatures);
    stroller_out(b);
    SUBCASE("stay") { b.reply("beastmaster.stay Wolf"); }
    SUBCASE("guard") { b.reply("beastmaster.guard Wolf"); }
    SUBCASE("attack") {
        creature(b, 70, 0, 6, kSkeletonFoe);
        b.look(1, 0, 11, 0, 0);
        b.reply("beastmaster.attack");
    }
    strolls_from(b, 1234, 13);
    ai_of(b, 1234).guardEntityId.id = 1;
    a_tenth(b);
    CHECK(state_of(b, 1234) == kStrollState);
}

TEST_CASE("stroll: not while it is ridden") {
    RideRig b;
    b.mounted();
    b.seconds(6);
    strolls_from(b, 1234, 13);
    a_tenth(b);
    CHECK(state_of(b, 1234) == kStrollState);
}

TEST_CASE("stroll: a wild creature is left alone") {
    BeastRig b(kNatures);
    stroller_out(b);
    b.beast(700, kWolfGraph, 12, 0, kWildBeast, 50, 50);
    strolls_from(b, 700, 20);
    b.seconds(1);
    CHECK(state_of(b, 700) == kStrollState);
}

TEST_CASE("stroll: a test can turn the ending off") {
    BeastRig b(kNatures);
    b.edit_main("\tas_player = nil\n\tif not ok then error(err, 0) end\nend)\n",
                "\nemf.command(\"keep_strolls\", \"test\", function(_, a) pack.keep_strolls = a[1] == \"on\" end)\n");
    stroller_out(b);
    b.reply("beastmaster.keep_strolls on");
    strolls_from(b, 1234, 20);
    b.seconds(1);
    CHECK(state_of(b, 1234) == kStrollState);
    b.reply("beastmaster.keep_strolls off");
    a_tenth(b);
    CHECK(state_of(b, 1234) == kIdleState);
}

TEST_CASE("riding: /beastmaster ride asks for a seat on the wolf at its saddle height; ride again gets off") {
    RideRig b;
    b.wolf();
    CHECK(b.reply("beastmaster.ride Wolf") == "You climb on Wolf. Jump: it attacks. Hold Sneak to get off.");
    CHECK(b.rides() == "beastmaster-rides:ride.changed server|ride.begin 1234 1 0.6 8c0f4ec7-f7db-4bce-9f71-5e4fb5fda344");
    b.rides("answer ok");
    b.rides("tell 1234 riding");
    CHECK(b.reply("beastmaster.ride") == "You get off Wolf.");
    CHECK(says(b.rides(), ";ride.end 1234"));
    b.rides("tell 1234 ended Voluntary");
    CHECK(says(b.reply("beastmaster.ride Wolf"), "You climb on Wolf"));
}

TEST_CASE("catch up: not while it is ridden") {
    RideRig b;
    b.wolf();
    slow_kind(b, 1234);
    follows_from(b, 1234, 20);
    a_tenth(b);
    REQUIRE(speed_of(b, 1234) == doctest::Approx(kCatch));
    place(b.r.fake, 1234, 2, 10, 0);
    a_tenth(b);
    b.reply("beastmaster.ride Wolf");
    b.rides("answer ok");
    b.rides("tell 1234 riding");
    follows_from(b, 1234, 20);
    a_tenth(b);
    CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("tips: the first beast that lets its owner ride it is told once, with the key; not below loyalty 3") {
    RideRig b({{"tips", "1"}});
    wolf_out(b);
    place(b.r.fake, 1234, 2, 10, 0);
    b.seconds(70);
    CHECK_FALSE(noted(b, "lets you ride it"));
    RideRig c({{"tips", "1"}});
    c.wolf();
    c.seconds(70);
    CHECK(noted(c, "Wolf lets you ride it now: stand beside it and press End."));
    c.r.fake.notes.clear();
    c.seconds(70);
    CHECK_FALSE(noted(c, "lets you ride it"));
}

TEST_CASE("riding: the ride key climbs on the beast beside you, and again gets off; the game leaves the key free") {
    CHECK_FALSE(game_bindings::is_game_key("End"));
    RideRig b;
    b.wolf();
    press(b, VK_END);
    CHECK(says(b.rides(), "ride.begin 1234 1"));
    CHECK(b.noted("You climb on Wolf"));
    b.rides("answer ok");
    b.rides("tell 1234 riding");
    press(b, VK_END);
    CHECK(says(b.rides(), "ride.end 1234"));
}

TEST_CASE("riding: a joined player's ride key asks the server, which answers for their own beasts") {
    RideRig b({}, true);
    wolf_out(b);  // the host's
    b.seconds(1);
    from_player(b, 2, 0xBB, R"({"t":"ride"})");
    b.seconds(1);
    CHECK(told(b, 2, "No beast of yours that can carry you is near."));
}

namespace {
// The mod as it ships, with a Rides mod left in kiln/mods; Wolf (1234) out beside its owner at loyalty 3.
struct NoRideRig : RideRig {
    explicit NoRideRig(const std::map<std::string, std::string>& settings = {}, bool net = false) : RideRig(settings, net, false) {
        wolf();
    }
    bool untouched() { return rides() == "nil|"; }  // the Rides mod was never asked for anything
};
}  // namespace

TEST_CASE("no riding: no command, no key, and nothing on the wheel or the Orders page; a Rides mod left there is not asked") {
    NoRideRig b;
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Stay") >= 0);
    CHECK(index_of(b.r.fake.wheels[0].items, "Ride") < 0);
    b.r.fake.notes.clear();
    press(b, VK_END);
    b.seconds(1);
    CHECK_FALSE(noted(b, "Wolf"));
    CHECK_FALSE(says(b.reply("beastmaster.ride Wolf"), "climb"));
    const std::string words = b.reply("beastmaster ride");
    CHECK(says(words, "stay"));
    CHECK_FALSE(says(words, "ride"));
    CHECK(b.untouched());
}

TEST_CASE("no riding: a 1.37.2 game's ride key gets no answer") {
    NoRideRig b({}, true);
    b.r.fake.tells.clear();
    from_player(b, 2, 0xBB, R"({"t":"ride"})");
    from_player(b, 1, 0xAA, R"({"t":"ride"})");
    b.seconds(1);
    for (const auto& [player, text] : b.r.fake.tells) CHECK_FALSE(says(text, "rid"));
    CHECK(b.untouched());
}

TEST_CASE("no riding: no tip, no word of the Rides mod, and nothing in the guide") {
    NoRideRig b({{"tips", "1"}});
    b.seconds(130);
    CHECK_FALSE(noted(b, "ride"));
    CHECK_FALSE(noted(b, "Rides"));
    CHECK(b.untouched());

    BeastRig c;
    three_beasts(c);
    at_stable(c);
    press(c, kE);
    click(c, "tab.guide");
    CHECK(shows(shown(c), "Pack beasts"));
    CHECK_FALSE(shows(shown(c), "Riding"));
    CHECK_FALSE(shows(shown(c), "Ride"));
    CHECK_FALSE(shows(shown(c), "ride"));
}

TEST_CASE("no riding: sharing lends a beast for Stay and Follow, and says no more; what 1.37.2 saved is kept") {
    NoRideRig b;
    CHECK(b.reply("beastmaster.share Wolf") == "Wolf is shared: other players may tell it to Stay or Follow.");
    place(b.r.fake, 1234, 28, 10, 0);
    b.look(2, 30, 10.5, 0, 270);
    CHECK(says(b.reply("beastmaster.inspect", 2, 0xBB), "It is shared: you may tell it to stay."));
    CHECK(b.reply("beastmaster.stay", 2, 0xBB) == "Wolf stays here. Follow sends it back to its owner.");

    BeastRig c;
    write(c.data, "b 0x00000000000000aa wolf 0 0 Fang\nsh 0x00000000000000aa Fang\n");
    c.r.fake.session = 2;
    fire_load(1);
    c.seconds(1);
    CHECK(says(c.reply("beastmaster.list"), ", shared"));
    c.reply("beastmaster.rename Fang Rex");
    CHECK(says(c.saved(), "sh 0x00000000000000aa Rex"));
    at_stable(c);
    press(c, kE);
    click(c, "beast.Rex");
    CHECK(shows(shown(c), "Shared: yes"));
    CHECK_FALSE(shows(shown(c), "ride"));
}

TEST_CASE("riding: every kind with a saddle but the pack beasts has an attack of its own body") {
    RideRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"strikes\", \"test\", function()\n"
                "  local r, t, n = require('riding'), {}, 0\n"
                "  for _, sp in ipairs(require('species').list) do if r.saddle(sp.id) then n = n + 1\n"
                "    if not r.strike(sp.id) ~= (sp.carrier == true) then t[#t + 1] = sp.id end end end\n"
                "  emf.reply(n .. ':' .. table.concat(t, ' '))\n"
                "end)\n");
    const std::string s = b.reply("beastmaster.strikes");
    CAPTURE(s);
    CHECK(s.back() == ':');
    CHECK(std::atoi(s.c_str()) > 12);
}

TEST_CASE("riding: a beast whose armour changed is not spawned anew under its rider, but once they are off") {
    RideRig b(kCare);
    b.r.fake.item_names[kFur] = "Material_T1_Dried_Fur";
    write(b.data, "b 0x00000000000000aa white_wolf 0 0 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    next_beast(b, 1234);
    REQUIRE(b.reply("beastmaster.call Fang").find("comes") != std::string::npos);
    b.reply("beastmaster.loyalty Fang 3");
    place(b.r.fake, 1234, 2, 10, 0);
    b.seconds(1);
    CHECK(says(b.reply("beastmaster.ride Fang"), "You climb on Fang"));
    b.rides("answer ok");
    b.rides("tell 1234 riding");
    b.reply("beastmaster.armour hide Fang");
    REQUIRE(b.r.fake.takes.size() == 1u);
    const EmfItemsRequest t = b.r.fake.takes.back();
    t.cb(kServer, t.entity, t.item, t.count, t.count, t.user);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = b.r.fake.attrs[{1234, EMF_ATTR_MAX_HEALTH}] = 100;
    b.seconds(10);
    CHECK(b.r.fake.spawns.size() == 1u);
    b.rides("tell 1234 ended Voluntary");
    next_beast(b, 1235);
    b.seconds(8);
    CHECK(b.r.fake.spawns.size() == 2u);
    CHECK(destroyed(b, 1234));
}

TEST_CASE("riding: refused too far away, too small, too young a friendship, or not out") {
    RideRig b;
    wolf_out(b);
    CHECK(b.reply("beastmaster.ride Wolf") == "Wolf does not carry you yet: it needs loyalty 3. Fight together, or train it.");
    b.reply("beastmaster.loyalty Wolf 3");
    place(b.r.fake, 1234, 20, 10, 0);
    CHECK(b.reply("beastmaster.ride Wolf") == "Go to Wolf first: it is 20 m away.");
    CHECK(b.reply("beastmaster.ride") == "No beast of yours that can carry you is near.");
    place(b.r.fake, 1234, 2, 10, 0);
    b.reply("beastmaster.give rat");
    CHECK(b.reply("beastmaster.ride Rat") == "Rat is too small to ride.");
    CHECK(b.reply("beastmaster.ride Nobody") == "No such beast (/beastmaster list shows yours).");
    b.reply("beastmaster.dismiss Wolf");
    CHECK(b.reply("beastmaster.ride Wolf") == "Wolf is not out: call it first.");
    CHECK(says(b.rides(), "server|"));
    CHECK(!says(b.rides(), "ride.begin"));
}

TEST_CASE("riding: without the C# mod the player hears what is missing, and the wheel offers no ride") {
    RideRig b;
    b.wolf();
    const auto on_wheel = [&b](const char* label) {
        b.r.fake.wheels.clear();
        press(b, VK_F3);
        REQUIRE(b.r.fake.wheels.size() == 1);
        const int at = index_of(b.r.fake.wheels[0].items, label);
        return at >= 0 && at < 8;  // on the first page
    };
    CHECK(on_wheel("Ride"));
    b.reply("beastmaster.ride Wolf");
    CHECK(on_wheel("Get off"));
    b.reply("beastmaster.ride");
    b.rides("tell 1234 ended Voluntary");
    b.rides("absent");
    CHECK(b.reply("beastmaster.ride Wolf") == "Riding needs the Beastmaster Rides mod (it comes with Beastmaster, for Kiln).");
    CHECK(!on_wheel("Ride"));
}

TEST_CASE("riding: a refused seat, or a ride that never began, leaves no ride behind") {
    RideRig b;
    b.wolf();
    b.reply("beastmaster.ride Wolf");
    b.rides("answer no");
    CHECK(says(b.reply("beastmaster.ride Wolf"), "You climb on Wolf"));
    b.rides("answer ok");
    b.rides("tell 1234 ended OutOfRange");
    CHECK(says(b.reply("beastmaster.ride Wolf"), "You climb on Wolf"));
    b.seconds(12);  // no word of it any more
    CHECK(says(b.reply("beastmaster.ride Wolf"), "You climb on Wolf"));
}

TEST_CASE("riding: the rider counts as falling, but no beast steps aside for it; on foot again a fall counts") {
    RideRig b;
    b.mounted();
    moving_as(b.r.fake, 1, 2);
    for (int i = 1; i <= 5; ++i) {  // down a long slope, 4 m a second
        place(b.r.fake, 1, 4.0 * i, 60 - 4.0 * i, 0);
        place(b.r.fake, 1234, 4.0 * i, 60 - 4.0 * i, 0);
        b.seconds(1);
    }
    CHECK(!contains(b.r.fake.destroyed, 1234));
    b.rides("tell 1234 ended Voluntary");
    for (int i = 1; i <= 5; ++i) {
        place(b.r.fake, 1, 20, 40 - 6.0 * i, 0);
        b.seconds(1);
    }
    CHECK(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("riding: a ridden beast is not pulled back and leaves its post; after the ride the leash is back") {
    RideRig b;
    b.wolf();
    b.reply("beastmaster.stay Wolf");
    b.reply("beastmaster.ride Wolf");
    b.rides("answer ok");
    b.rides("tell 1234 riding");
    CHECK(says(b.reply("beastmaster.list"), "Wolf"));
    CHECK(!says(b.reply("beastmaster.list"), "out, stays"));
    CHECK(says(b.reply("beastmaster.list"), "out, ridden"));
    place(b.r.fake, 1234, 90, 10, 0);
    b.seconds(5);
    CHECK(teleports_of(b.r.fake, 1234) == 0);
    b.rides("tell 1234 ended Voluntary");
    b.seconds(5);
    CHECK(teleports_of(b.r.fake, 1234) >= 1);
}

TEST_CASE("riding: Attack and Stay leave the ridden beast to its rider") {
    RideRig b;
    b.mounted();
    CHECK(b.reply("beastmaster.stay Wolf") == "You are riding Wolf: get off first.");
    CHECK(!says(b.reply("beastmaster.list"), "out, stays"));
}

// ---- a review's finds (2026-12) ----
TEST_CASE("known buildings: only a player whose game shows them, in the world a while, can miss one") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"knowntest\", \"test\", function()\n"
                "  local present = { b = 2 }\n"
                "  local w = { position = function() return 5, 0, 0 end }\n"
                "  local k = require('known').new('d', { found = function() return {} end, present = function() return present end })\n"
                "  k:load('d 0.0 0.0 0.0 -')\n"
                "  local at, gone = 0, nil\n"
                "  local function run(s) for _ = 1, s do at = at + 1; k:refresh(w, at, function() gone = at end) end end\n"
                "  run(200)\n"  // player 2 has no Beastmaster on their game
                "  local out = tostring(gone)\n"
                "  present = { a = 1 }; run(60)\n"  // the host, whose world may still stream in
                "  out = out .. ' ' .. tostring(gone); run(20)\n"
                "  emf.reply(out .. ' ' .. tostring(gone ~= nil))\n"
                "end)\n");
    CHECK(b.reply("beastmaster.knowntest") == "nil nil true");
}

TEST_CASE("names are cut between characters, never inside one") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.command(\"cuttest\", \"test\", function()\n"
                "  local breeding, zh = require('breeding'), ('\\u{72FC}'):rep(6)\n"
                "  emf.reply(breeding.parents_text({ family_tree = { { name = zh }, { name = 'Bartholomew the Great' } } }))\n"
                "end)\n");
    CHECK(b.reply("beastmaster.cuttest") == "\xE7\x8B\xBC\xE7\x8B\xBC\xE7\x8B\xBC\xE7\x8B\xBC.. and Bartholomew th..");
}

TEST_CASE("track: the beast turns toward the scent, but not under its rider") {
    BeastRig a;
    wolf_out(a);
    a.beast(50, kWolfGraph, 0, 30, kWildBeast, 100, 100);
    a.reply("beastmaster.track");
    CHECK(teleports_of(a.r.fake, 1234) == 1);
    RideRig b;
    b.mounted();
    b.beast(50, kWolfGraph, 0, 30, kWildBeast, 100, 100);
    CHECK(says(b.reply("beastmaster.track"), "has a scent"));
    CHECK(teleports_of(b.r.fake, 1234) == 0);
}

TEST_CASE("riding: a pack beast carries you at once, as it earns no loyalty, and with it alone out Ride is on the wheel") {
    RideRig b;
    b.reply("beastmaster.give packcamel");
    out_at(b, "1", 1234, 2, 0);
    b.seconds(1);
    b.r.fake.wheels.clear();
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Ride") >= 0);
    CHECK(says(b.reply("beastmaster.ride 1"), "You climb on Pack camel. Hold Sneak"));
}

TEST_CASE("riding: a busy bridge refuses one try, not riding for good") {
    RideRig b;
    b.wolf();
    b.rides("busy on");
    CHECK(says(b.reply("beastmaster.ride Wolf"), "You cannot ride Wolf now"));
    b.rides("busy off");
    CHECK(says(b.reply("beastmaster.ride Wolf"), "You climb on Wolf"));
}

TEST_CASE("riding: a beast lying down gets up when its owner climbs on, and stays up") {
    RideRig b;
    b.reply("beastmaster.give wolf");
    roaming(b, "Wolf", 1234, 0, 4);
    b.reply("beastmaster.loyalty Wolf 3");
    b.seconds(12);
    for (int i = 0; i < 120 && !asleep(b, 1234); ++i) b.seconds(1);
    REQUIRE(asleep(b, 1234));
    b.reply("beastmaster.ride Wolf");
    b.rides("answer ok");
    b.rides("tell 1234 riding");
    b.seconds(1);
    CHECK(awake(b, 1234));
    b.seconds(15);
    CHECK(awake(b, 1234));
}

TEST_CASE("ability: a breath leaves a rat near the bitten foe alone, unless critters are foes") {
    for (const bool spare : {true, false}) {
        AbilityRig b("frost_wolf");
        b.r.fake.settings["beastmaster.spare_critters"] = spare ? "1" : "0";
        place(b.r.fake, 1234, 0, 10, 7);
        b.beast(72, kRatGraph, 1, 10, kWildBeast, 30, 30);
        b.seconds(2);
        b.clear();
        b.bite();
        CHECK(b.r.fake.buff_asks.size() == (spare ? 1u : 2u));
    }
}

namespace {
// Gives the mod a wheel with rings; "beastmaster.tree" replies its entries, those of the rings too, joined with |.
void ring_wheel(BeastRig& b) {
    b.edit_main("local wild_mod = require(\"wild\")\n",
                "emf.wheel_rings = function() return 3 end\n"
                "emf.wheel_section = function(g, n, t, fn) TREE = t PICK = function(w, l, p) fn(w, nil, l, p) end end\n"
                "emf.wheel = function(n, t, k, fn) TREE = t PICK = function(w, l, p) fn(w, nil, p) end return true end\n"
                "emf.command(\"tree_pick\", \"<label>\", function(w, a)\n"
                "  local l = table.concat(a, ' ')\n"
                "  for i, e in ipairs(TREE) do\n"
                "    if e == l then PICK(w, l, { i }) end\n"
                "    for j, x in ipairs(type(e) == 'table' and e or {}) do if x == l then PICK(w, l, { i, j }) end end end end)\n"
                "emf.command(\"tree\", \"test\", function()\n"
                "  local out = {}\n"
                "  local function walk(t) for _, e in ipairs(t or {}) do out[#out + 1] = type(e) == 'table' and (e.label or e[1]) or tostring(e)\n"
                "    if type(e) == 'table' then walk(e) end end end\n"
                "  walk(TREE)\n"
                "  emf.reply(table.concat(out, '|'))\n"
                "end)\n");
}
}  // namespace

TEST_CASE("riding: Get off is on the ring wheel, also while the beasts are aside") {
    RideRig b;
    ring_wheel(b);
    b.mounted();
    b.reply("beastmaster.aside");
    b.seconds(1);
    press(b, VK_F3);
    const std::string t = b.reply("beastmaster.tree");
    CAPTURE(t);
    CHECK(says(t, "Get off"));
}

TEST_CASE("call all: on the ring wheel All is in the Call ring while two or more can come") {
    BeastRig b;  // level 10: two slots
    ring_wheel(b);
    for (const char* s : {"wolf", "boar", "hound"}) b.reply(std::string("beastmaster.give ") + s);
    b.spawnable(1);
    press(b, VK_F3);
    std::string t = b.reply("beastmaster.tree");
    CAPTURE(t);
    CHECK(says(t, "Call (3 at home)|Wolf|Boar|Hound|All"));
    b.reply("beastmaster.call Wolf");
    b.seconds(1);
    press(b, VK_F3);
    t = b.reply("beastmaster.tree");
    CHECK(says(t, "Call (2 at home)|Boar|Hound"));
    CHECK_FALSE(says(t, "|All"));
}

TEST_CASE("own mode: looking at a beast of yours, the ring wheel's Mode ring is that beast's; else it is everybody's") {
    BeastRig b;
    ring_wheel(b);
    wolf_out(b);
    place(b.r.fake, 1234, 0, 10, 5);
    b.look(1, 0, 10.5, 0, 180);
    b.seconds(1);
    press(b, VK_F3);
    CHECK(says(b.reply("beastmaster.tree"), "|Mode (defending)|Passive|Assist|Defending (now)|Aggressive|"));
    b.look(1, 0, 10.5, 0, 0);
    press(b, VK_F3);
    CHECK(says(b.reply("beastmaster.tree"), "|Wolf's mode (as the others)|As the others: Wolf (now)|Passive: Wolf|Assist: Wolf|Defending: Wolf|Aggressive: Wolf|"));
    b.reply("beastmaster.tree_pick Aggressive: Wolf");
    b.seconds(1);
    CHECK(b.noted("Wolf is aggressive"));
    press(b, VK_F3);
    CHECK(says(b.reply("beastmaster.tree"), "|Wolf's mode (aggressive)|As the others: Wolf|Passive: Wolf|Assist: Wolf|Defending: Wolf|Aggressive: Wolf (now)|"));
    b.reply("beastmaster.tree_pick As the others: Wolf");
    b.seconds(1);
    CHECK(b.noted("Wolf fights as the others (defending)."));
}

TEST_CASE("first wheel: without a beast the ring wheel has only the Tame ring and the stable hint; with the first one the rest, in the same order") {
    BeastRig b;
    ring_wheel(b);
    b.seconds(1);
    press(b, VK_F3);
    CHECK(b.reply("beastmaster.tree") == "Tame|Tame (weakened)|Feed (bait)|Inspect|Track|Stable: animal bed");
    b.reply("beastmaster.give wolf");
    press(b, VK_F3);
    CHECK(b.reply("beastmaster.tree") == "Tame|Tame (weakened)|Feed (bait)|Inspect|Track|Attack|Mode (defending)|Passive|Assist|"
                                         "Defending (now)|Aggressive|Stable: animal bed|Call Wolf");
}

TEST_CASE("first wheel: with only a pack beast there is what it can do: Call, then Orders without Guard, and Dismiss") {
    BeastRig b;
    ring_wheel(b);
    b.reply("beastmaster.give packllama");
    b.spawnable(1);
    press(b, VK_F3);
    std::string t = b.reply("beastmaster.tree");
    CAPTURE(t);
    CHECK(says(t, "Call Pack llama"));
    CHECK_FALSE(says(t, "Attack"));
    CHECK_FALSE(says(t, "Mode"));
    b.reply("beastmaster.pack");
    b.seconds(1);
    press(b, VK_F3);
    t = b.reply("beastmaster.tree");
    CHECK(says(t, "Orders|Stay|Go there|Follow|Whistle|Dismiss Pack llama"));
    CHECK_FALSE(says(t, "Attack"));
}

TEST_CASE("first wheel: the wheel without rings the same; a pack beast that stays gets Follow") {
    BeastRig b;
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1u);
    CHECK(b.r.fake.wheels[0].items ==
          std::vector<std::string>{"Tame (weakened)", "Feed (bait)", "Inspect", "Track", "Stable: animal bed"});
    b.reply("beastmaster.give packllama");
    b.spawnable(1);
    b.reply("beastmaster.pack");
    b.seconds(1);
    b.reply("beastmaster.stay");
    b.r.fake.wheels.clear();
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1u);
    const auto items = b.r.fake.wheels[0].items;
    CHECK(index_of(items, "Attack") < 0);
    CHECK(index_of(items, "Mode") < 0);
    CHECK(index_of(items, "Guard here") < 0);  // it never guards
    CHECK(index_of(items, "Follow") >= 0);
    CHECK(index_of(items, "Dismiss Pack llama") >= 0);
}

TEST_CASE("first wheel: Track without a beast that can says to tame one first") {
    BeastRig b;
    CHECK(says(b.reply("beastmaster.track"), "Tame a beast first: it does the tracking."));
    b.reply("beastmaster.give wolf");
    CHECK(says(b.reply("beastmaster.track"), "Call a beast first: it does the tracking."));
}

TEST_CASE("first wheel net: a joined player without a beast gets the short wheel, with rings and without, whatever the host has") {
    for (const bool ringed : {true, false}) {
        CAPTURE(ringed);
        BeastRig b({}, true);
        if (ringed) ring_wheel(b);
        b.r.fake.net_peer_version = 1;
        b.reply("beastmaster.give wolf");  // the host's
        press_client(b, VK_F3, /*keep=*/true);
        relay_up(b, 2, 0xBB);
        const auto down = sent_to(b, 2);
        relay_down(b, 2);
        g_held[VK_F3] = false;
        REQUIRE(!down.empty());
        CHECK(says(down.back(), "\"t\":\"wheel\""));
        CHECK(says(down.back(), "Track"));
        CHECK(says(down.back(), "Stable: animal bed"));
        CHECK_FALSE(says(down.back(), "Attack"));
        CHECK_FALSE(says(down.back(), "Mode"));
        if (ringed) CHECK(says(b.reply("beastmaster.tree"), "Tame|Tame (weakened)|"));
        else CHECK(b.r.fake.wheels.size() == 1u);
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    }
}

TEST_CASE("beastmaster net: a joined player whose wheel has rings gets the ring wheel; a pick in a ring runs on the server, once") {
    BeastRig b({}, true);
    ring_wheel(b);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    press_client(b, VK_F3, /*keep=*/true);
    REQUIRE(sent_up(b).size() == 1u);
    CHECK(says(sent_up(b)[0], "\"rings\":true"));
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    g_held[VK_F3] = false;
    const std::string t = b.reply("beastmaster.tree");
    CAPTURE(t);
    CHECK(says(t, "Tame|Tame (weakened)|Feed (bait)|Inspect|Track|Attack|Mode (defending)|Passive|"));
    CHECK(says(t, "Call Grey (wolf)"));
    CHECK_FALSE(says(t, "Fang"));
    // not from that wheel, not so labelled, not a path: nothing
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"path":"3,1","label":"Assist"})");
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"path":"9,9","label":"Passive"})");
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":9,"path":"3,1","label":"Passive"})");
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"path":{"a":1},"label":"Passive"})");
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"i":3,"label":"Passive"})");
    CHECK(says(b.reply("beastmaster.mode", 2, 0xBB), "defending"));
    b.reply("beastmaster.tree_pick Passive");
    const auto up = sent_up(b);
    REQUIRE(up.size() >= 1u);
    CHECK(says(up.back(), "\"path\":\"3,1\""));
    relay_up(b, 2, 0xBB);
    CHECK(says(b.reply("beastmaster.mode", 2, 0xBB), "Your beasts are passive"));
    CHECK(says(b.reply("beastmaster.mode"), "Your beasts are defending"));  // the host's own
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"path":"3,2","label":"Assist"})");  // used up
    CHECK(says(b.reply("beastmaster.mode", 2, 0xBB), "Your beasts are passive"));
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}

TEST_CASE("beastmaster net: a game with rings opens an older server's flat wheel; a ring message that is not one opens nothing") {
    BeastRig b({}, true);
    ring_wheel(b);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    press_client(b, VK_F3, /*keep=*/true);
    for (const char* bad : {R"({"t":"wheel","seq":1,"tree":5})", R"({"t":"wheel","seq":1,"tree":[]})", R"({"t":"wheel","seq":1,"tree":[{"l":5,"r":["A"]}]})",
                            R"({"t":"wheel","seq":1,"tree":[{"l":"A","r":[["B"]]}]})", R"({"t":"wheel","seq":1,"tree":[{"l":"A"}]})"}) {
        CAPTURE(std::string(bad));
        const std::string before = b.reply("beastmaster.tree");  // the host's, in this fake
        from_server(b, bad);
        CHECK(b.reply("beastmaster.tree") == before);
    }
    from_server(b, R"({"t":"wheel","seq":1,"labels":["Attack","Call Grey"]})");
    CHECK(b.reply("beastmaster.tree") == "Attack|Call Grey");
    g_held[VK_F3] = false;
}

// ---- the review of 2026-12-26 ----
TEST_CASE("review: a creature just called that has no health for a moment did not fall; one still without it after 5 s did") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    next_beast(b, 1234);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    REQUIRE(says(b.reply("beastmaster.call Wolf"), "comes"));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    CHECK_FALSE(b.noted("Wolf fell"));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 100;
    b.seconds(5);
    CHECK_FALSE(says(b.reply("beastmaster.list"), "rests"));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // seen alive: now it fell
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.list"), "rests"));

    BeastRig c;
    c.reply("beastmaster.give wolf");
    next_beast(c, 1234);
    REQUIRE(says(c.reply("beastmaster.call Wolf"), "comes"));
    c.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    c.seconds(8);
    CHECK(says(c.reply("beastmaster.list"), "rests"));
}

TEST_CASE("review: the world's first Large Stable leaves a beast on Stay beside it where it is") {
    BeastRig b({{"make_room", "0"}});
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\na 0x00000000000000aa Fang\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    out_at(b, "Fang", 1234, 8, 0);
    auto g = guid_bytes(kWolfGraph);
    g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
    b.r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, 1234}] = g;
    b.spawnable(1);
    CHECK(says(b.reply("beastmaster.stay Fang"), "stays here"));
    b.seconds(2);
    large_stable(b, 950, 10, 0);
    b.seconds(40);
    CHECK_FALSE(destroyed(b, 1234));
    CHECK_FALSE(b.noted("the game took it"));
}

TEST_CASE("review: getting off ends a ride the Rides mod forgot or refuses to end") {
    RideRig b;
    b.mounted();
    CHECK(says(b.reply("beastmaster.ride"), "You get off Wolf."));
    b.seconds(1);
    b.rides("answer no");
    CHECK_FALSE(says(b.reply("beastmaster.ride Wolf"), "You get off"));

    RideRig c;  // no answer at all
    c.mounted();
    c.reply("beastmaster.ride");
    c.seconds(12);
    CHECK_FALSE(says(c.reply("beastmaster.ride Wolf"), "You get off"));

    RideRig d;  // the mod is off
    d.mounted();
    d.rides("absent");
    d.reply("beastmaster.ride");
    CHECK_FALSE(says(d.reply("beastmaster.ride Wolf"), "You get off"));
}

TEST_CASE("review: a foe that lives on after the killing blow in its owner's name is a foe again") {
    BeastRig b;
    wolf_out(b);
    b.beast(60, "00000000-0000-0000-0000-000000000099", 0, 6, 4, 20, 100);
    armed(b, 1234);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 60));
    b.seconds(1);
    REQUIRE(b.r.fake.damages.size() == 1);
    b.r.fake.attrs[{60, EMF_ATTR_HEALTH}] = 20;  // it did not die of it
    b.reply("beastmaster.mode assist");
    b.seconds(3);
    deliver(b.r.fake, "HitEvent", hit_event(1, 60));
    b.seconds(1);
    CHECK(ordered(b, 1234) == 60u);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 60));
    b.seconds(1);
    CHECK(b.r.fake.damages.size() == 2);
}

TEST_CASE("review: beasts at home follow their owner's level; one not known yet writes no level") {
    BeastRig b;
    component<ecs::Level>(b.r.fake, 1).dataStorage[0] = 0;
    three_beasts(b);
    large_stable(b, 950, 10, 0);
    homes_ready(b, 3);
    b.seconds(33);
    REQUIRE(b.r.fake.spawns.size() == 3);
    CHECK(now_of<ecs::Level>(b, 1234).dataStorage[0] == 1);  // its own
    component<ecs::Level>(b.r.fake, 1).dataStorage[0] = 25;
    b.seconds(3);
    CHECK(now_of<ecs::Level>(b, 1234).dataStorage[0] == 25);
}

TEST_CASE("review: a hostile creature near lets the others idle when the only aggressive beast is on Stay") {
    RollRig b({{"call_cooldown_s", "0"}});
    b.roll(0.0);
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give boar");
    b.reply("beastmaster.loyalty Wolf 10");
    b.reply("beastmaster.loyalty Boar 10");
    roaming(b, "Wolf", 1234, 0, 4);
    out_at(b, "Boar", 1235, 3, 4);
    b.spawnable(1);
    b.reply("beastmaster.stay Boar");
    b.reply("beastmaster.mode Boar aggressive");
    creature(b, 70, 0, 20, kSkeletonFoe);
    b.seconds(14);
    CHECK(asleep(b, 1234));
}

TEST_CASE("review: a creature on a dead foe's id is not attacked for it") {
    BeastRig b;
    wolf_out(b);
    creature(b, 70, 0, 12, kSkeletonFoe);
    armed(b, 1234);
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(b.reply("beastmaster.attack") == "Your beasts attack (1).");
    one_step(b);
    REQUIRE(held(b, 1234));
    deliver(b.r.fake, "EntityDiedEvent", died_event(70));
    CHECK_FALSE(held(b, 1234));  // the order is over at once
}

TEST_CASE("review: a pair whose kinds this game no longer has waits and says so; with one known parent the young one is of its kind") {
    for (const bool both : {true, false}) {
        CAPTURE(both);
        for (int run = 0; run < (both ? 1 : 5); ++run) {
            BreedRig b;
            den(b, 970, 10, 0);
            b.seconds(32);
            b.pair();
            std::string s = b.saved();
            for (const std::string name : {" 0 0 Rex", " 0 0 Luna the Grey"}) {
                const size_t at = s.find("wolf" + name);
                REQUIRE(at != std::string::npos);
                if (both || name == " 0 0 Rex") s.replace(at, 4, "gonekind");
            }
            write(b.data, s);
            b.r.fake.session = 3 + run;
            fire_load(1);
            b.seconds(32);
            b.hours(28);
            CHECK(b.noted("the pack with their kind is not switched on") == both);
            CHECK(b.noted("have a young one: Wolf") == !both);
        }
    }
}

TEST_CASE("review: a name of several words can be renamed; the parents of a beast of a hyphenated kind load back") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");  // Wolf, Wolf 2
    CHECK(b.reply("beastmaster.rename Wolf 2 Rex") == "Wolf 2 is now called Rex.");
    CHECK(b.reply("beastmaster.rename Rex Old Grey One") == "Rex is now called Old Grey One.");
    CHECK(b.reply("beastmaster.rename Old Grey One Max") == "Old Grey One is now called Max.");
    CHECK(says(b.reply("beastmaster.loyalty Max 4"), "Max's loyalty is now 4"));
    const std::string line = "f 0x00000000000000aa snow-wolf:Rex,wolf:Mira Fang";
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\n" + line + "\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.reply("beastmaster.rename Fang Pip");
    b.seconds(1);
    CHECK(says(b.saved(), "snow-wolf:Rex,wolf:Mira Pip"));
}

TEST_CASE("review: gear that does not fit when a pack beast is let go stays kept at its level, for the next one") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    with_offers(b.r.api);
    write(b.data, "b 0x00000000000000aa packllama 0 0 Pack llama\nc 0x00000000000000aa 273 7 0 0\nc 0x00000000000000aa 546 1 12 3\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    at_stable(b);
    const size_t before = b.r.fake.puts.size();
    b.reply("beastmaster.release Pack llama");
    b.reply("beastmaster.release Pack llama");
    REQUIRE(b.r.fake.puts.size() == before + 2);
    const EmfItemsRequest wood = b.r.fake.puts[before], sword = b.r.fake.puts[before + 1];
    const size_t gives = b.r.fake.gives.size();
    wood.cb(kServer, wood.entity, wood.item, wood.count, 0, wood.user);    // a full bag
    sword.cb(kServer, sword.entity, sword.item, sword.count, 0, sword.user);
    b.seconds(1);
    CHECK(b.r.fake.gives.size() == gives + 1);  // the wood only
    CHECK(says(b.saved(), "c 0x00000000000000aa 546 1 12 3"));
    CHECK(b.noted("Your next pack beast brings it"));
}

TEST_CASE("review: a pack beast sent home while its bag is refilled keeps its items once") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    llama_with_bag(b);
    b.reply("beastmaster.pack");
    REQUIRE(says(b.reply("beastmaster.pack"), "comes"));
    const size_t before = b.r.fake.puts.size();
    bag_of(b, 1235, 5010);
    b.seconds(1);
    REQUIRE(b.r.fake.puts.size() == before + 1);
    const EmfItemsRequest p = b.r.fake.puts[before];
    const size_t gives = b.r.fake.gives.size();
    b.reply("beastmaster.pack");  // home before the game answered
    p.cb(kServer, p.entity, p.item, p.count, 0, p.user);
    b.seconds(1);
    CHECK(b.r.fake.gives.size() == gives);
    CHECK(b.r.fake.puts.size() == before + 1);
    CHECK(says(b.saved(), "c 0x00000000000000aa 273 7 0 0"));
}

TEST_CASE("review: a pair begun can be parted from the window with breeding switched off") {
    BreedRig b;
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    b.r.fake.settings["beastmaster.breeding"] = "0";
    at_stable(b);
    press(b, kE);
    click(b, "beast.Rex");
    CHECK(shows(shown(b), "End pair"));
    click(b, "part");
    click(b, "part");
    CHECK(says(b.reply("beastmaster.pair"), "None of your beasts is paired"));
}

TEST_CASE("review: in the chat a long answer comes in at most 10 lines, with nothing left out") {
    BeastRig b({{"collection_max", "16"}});
    std::string s;
    for (int i = 1; i <= 14; ++i) s += "b 0x00000000000000bb wolf 0 0 Fang" + std::to_string(i) + "x\n";
    write(b.data, s);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    for (const char* cmd : {"beastmaster.list", "beastmaster.journal", "beastmaster.talents Fang1x"}) {
        CAPTURE(std::string(cmd));
        const std::string t = b.reply(cmd, 2, 0xBB);
        CHECK(std::count(t.begin(), t.end(), '\n') < 10);
    }
    const std::string t = b.reply("beastmaster.list", 2, 0xBB);
    for (int i = 1; i <= 14; ++i) CHECK(says(t, "Fang" + std::to_string(i) + "x"));
}

TEST_CASE("guide: the Beasts window has a Guide tab with this game's own numbers; a part that is off is not in it") {
    BeastRig b({{"tame_health_pct", "40"}, {"feed_count", "1"}, {"breeding", "0"}});
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    click(b, "tab.guide");
    CHECK(shows(shown(b), "below 40 % health"));
    CHECK(shows(shown(b), "Hold F3 and choose Tame."));
    CHECK(shows(shown(b), "choose Feed once"));
    CHECK_FALSE(shows(shown(b), "Breeding Den"));
    click(b, "tab.stable");
    CHECK_FALSE(shows(shown(b), "Hold F3 and choose Tame."));
}

TEST_CASE("guide: in the game look it is a row of the list with a page of its own") {
    LookRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    b.look("ev click tab.guide");
    const std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "tab.journal=Journal,tab.guide=Guide*|"));
    CHECK(kiln_has(s, "|detail H=Guide,S=Tame,-=Beat a wild beast"));
    b.look("ev click beast.Tusk");
    CHECK(kiln_has(b.look(), "|detail H=Tusk,"));
}

TEST_CASE("guide: /beastmaster guide names its topics, and tells one; a joined player reads no key of the host's") {
    BeastRig b;
    CHECK(says(b.reply("beastmaster.guide"), "one of: tame, call, fight, loyalty, stable"));
    CHECK(says(b.reply("beastmaster.guide tame"), "Hold F3"));
    const std::string t = b.reply("beastmaster.guide tame", 2, 0xBB);
    CHECK(says(t, "Open the beast wheel and choose Tame."));
    CHECK_FALSE(says(t, "F3"));
    CHECK(says(b.reply("beastmaster.guide xyz"), "No such topic."));
}

TEST_CASE("first pack beast: the guide has a topic for pack beasts: what makes one and where to call it") {
    BeastRig b;
    CHECK(says(b.reply("beastmaster.guide"), "pack beasts"));
    const std::string t = b.reply("beastmaster.guide pack");
    CHECK(says(t, "Harness"));
    CHECK(says(t, "at the Workbench"));
    CHECK(says(t, "Call in the Beasts window"));
    CHECK(says(t, "/beastmaster pack"));
}

// ---- a server's limits on beasts out (1.34, limits.lua) ----
namespace {
// Two players with beasts, a level high enough for four slots, and no wait or mana for a call.
struct LimitRig : RideRig {
    LimitRig(const std::string& data, std::map<std::string, std::string> settings = {}) : RideRig(with(std::move(settings))) {
        set_level(*this, 1, 30);
        set_level(*this, 2, 30);
        write(this->data, data);
        r.fake.session = 2;
        spawnable(20);
        fire_load(1);
        seconds(2);
    }
    static std::map<std::string, std::string> with(std::map<std::string, std::string> s) {
        s.emplace("call_cooldown_s", "0");
        s.emplace("call_mana_pct", "0");
        return s;
    }
    void limit(const char* key, const char* n) { r.fake.settings[std::string("beastmaster.") + key] = n; }
    std::string two(const std::string& cmd) { return reply("beastmaster." + cmd, 2, 0xBB); }
    bool told_two(const std::string& part) {
        for (const auto& [player, text] : r.fake.tells)
            if (player == 2 && says(text, part)) return true;
        return false;
    }
    int out(int player) {  // how many of their beasts the list says are out
        const std::string l = player == 1 ? reply("beastmaster.list") : two("list");
        int n = 0;
        for (size_t at = 0; (at = l.find(", out", at)) != std::string::npos; ++at) ++n;
        return n;
    }
};
const std::string kA = " 0x00000000000000aa ", kB = " 0x00000000000000bb ";
std::string line(const std::string& account, const std::string& species, bool is_out, const std::string& name) {
    return "b" + account + species + " 0 " + (is_out ? "1 " : "0 ") + name + "\n";
}
}  // namespace

TEST_CASE("limits: none at the start; per player, a call over it is refused in a line; the pack beast still comes") {
    LimitRig b(line(kA, "wolf", false, "Fang") + line(kA, "boar", false, "Tusk") + line(kA, "packllama", false, "Llama"));
    CHECK(b.reply("beastmaster.slots") == "Active slots: 4");
    b.limit("player_beasts_max", "1");
    CHECK(says(b.reply("beastmaster.call Fang"), "comes"));
    CHECK(b.reply("beastmaster.call Tusk") == "Tusk cannot come: this server allows 1 beast out per player.");
    CHECK(b.reply("beastmaster.call all") == "None can come: this server allows 1 beast out per player.");
    CHECK(says(b.reply("beastmaster.call Llama"), "comes"));
    CHECK(b.reply("beastmaster.slots") == "Active slots: 4. This server allows 1 beast out per player.");
    b.limit("player_beasts_max", "0");
    CHECK(says(b.reply("beastmaster.call Tusk"), "comes"));
}

TEST_CASE("limits: on the whole server the players share the places, pack beasts too; Call all brings what fits") {
    LimitRig b(line(kA, "wolf", false, "Fang") + line(kA, "boar", false, "Tusk") + line(kA, "wolf", false, "Rex") +
               line(kB, "wolf", false, "Grey") + line(kB, "packllama", false, "Llama"), {{"server_beasts_max", "3"}});
    CHECK(says(b.two("call Grey"), "comes"));
    const std::string all = b.reply("beastmaster.call all");
    CAPTURE(all);
    CHECK(says(all, "Fang"));
    CHECK(says(all, "Tusk"));
    CHECK_FALSE(says(all, "Rex"));
    CHECK(b.reply("beastmaster.call Rex") == "Rex cannot come: this server allows 3 beasts out in all, and they are out.");
    CHECK(b.two("call Llama") == "Llama cannot come: this server allows 3 beasts out in all, and they are out.");
    CHECK(says(b.reply("beastmaster.slots"), "This server allows 3 beasts out in all (3 now)."));
    b.seconds(3);
    CHECK(b.out(1) == 2);
    b.reply("beastmaster.dismiss Tusk");
    CHECK(says(b.two("call Llama"), "comes"));
}

TEST_CASE("limits: a player's limit lowered while beasts are out sends the last ones home, and they are told") {
    LimitRig b(line(kA, "wolf", true, "Fang") + line(kA, "boar", true, "Tusk") + line(kA, "packllama", true, "Llama") +
               line(kA, "wolf", true, "Rex"));
    REQUIRE(b.out(1) == 4);
    b.limit("player_beasts_max", "1");
    b.seconds(2);
    CHECK(b.noted("Tusk goes home: this server allows 1 beast out per player."));
    b.seconds(6);  // the next one once that was read
    CHECK(b.noted("Rex goes home: this server allows 1 beast out per player."));
    const std::string l = b.reply("beastmaster.list");
    CAPTURE(l);
    CHECK(says(l, "Fang - wolf, loyalty 1, out"));
    CHECK(says(l, "Llama - pack llama, loyalty 1, out"));
    CHECK(b.out(1) == 2);
}

TEST_CASE("limits: the server's limit lowered takes from whoever has most out, and pack beasts last") {
    LimitRig b(line(kA, "wolf", true, "Fang") + line(kA, "boar", true, "Tusk") + line(kA, "wolf", true, "Rex") +
               line(kA, "packllama", true, "Llama") + line(kB, "wolf", true, "Grey"));
    b.limit("server_beasts_max", "3");
    b.seconds(2);
    CHECK(b.noted("Rex goes home: this server allows 3 beasts out in all."));
    CHECK(b.out(1) == 2);
    CHECK(b.out(2) == 1);
    b.limit("server_beasts_max", "1");
    b.seconds(2);
    const std::string l = b.reply("beastmaster.list");
    CAPTURE(l);
    CHECK(says(l, "Llama - pack llama, loyalty 1, out"));
    CHECK(b.out(1) + b.out(2) == 1);
    CHECK(b.told_two("Grey goes home: this server allows 1 beast out in all."));
}

TEST_CASE("limits: a beast that rests or stepped aside keeps its place, and comes back") {
    LimitRig b(line(kA, "wolf", true, "Fang") + line(kB, "wolf", false, "Grey"), {{"server_beasts_max", "1"}, {"rest_s", "20"}});
    b.reply("beastmaster.aside");
    b.seconds(2);
    CHECK(says(b.two("call Grey"), "cannot come"));
    b.reply("beastmaster.aside");
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() == 2);
    const uint32_t id = b.r.fake.next_spawn_id - 1;
    b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 0;
    deliver(b.r.fake, "EntityDiedEvent", died_event(id));
    b.seconds(5);
    REQUIRE(says(b.reply("beastmaster.list"), "then comes back"));
    CHECK(says(b.two("call Grey"), "cannot come"));
    b.seconds(20);
    CHECK(b.r.fake.spawns.size() == 3);
    CHECK(b.noted("Fang is back"));
}

TEST_CASE("limits: a player who leaves gives their place up; back on a full server their beast waits at home, as it was") {
    LimitRig b(line(kA, "wolf", false, "Fang") + line(kB, "wolf", true, "Grey") + "y" + kB + "100 Grey\n", {{"server_beasts_max", "1"}});
    CHECK(says(b.reply("beastmaster.call Fang"), "cannot come"));
    remove_entity(b.r.fake, 2);
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.call Fang"), "comes"));
    const size_t spawned = b.r.fake.spawns.size();
    add_player(b.r.fake, 2, 0xBB, 30, 10, 0);
    add_entity(b.r.fake, 2);
    b.seconds(3);
    CHECK(b.r.fake.spawns.size() == spawned);
    CHECK(b.told_two("Grey goes home: this server allows 1 beast out in all."));
    CHECK(says(b.two("list"), "Grey - wolf, loyalty 5, at home"));
    CHECK(b.out(1) == 1);
    b.reply("beastmaster.dismiss Fang");
    CHECK(says(b.two("call Grey"), "comes"));
}

TEST_CASE("limits: a beast tamed over the limit is yours and goes home") {
    LimitRig b(line(kA, "wolf", true, "Fang"), {{"player_beasts_max", "1"}});
    tame_wolf(b);
    CHECK(b.noted("You tamed a wolf: Wolf. It goes home: this server allows 1 beast out per player."));
    CHECK(b.out(1) == 1);
    CHECK(says(b.reply("beastmaster.list"), "Wolf - wolf, loyalty 1, at home"));
}

TEST_CASE("limits: a ridden beast stays out until its rider is off") {
    LimitRig b(line(kA, "wolf", true, "Fang") + line(kA, "wolf", true, "Rex") + "y" + kA + "450 Rex\n");
    const uint32_t rex = b.r.fake.next_spawn_id - 1;
    place(b.r.fake, rex, 1, 10, 0);
    REQUIRE(says(b.reply("beastmaster.ride Rex"), "You climb on Rex"));
    b.rides("answer ok");
    b.rides("tell " + std::to_string(rex) + " riding");
    b.limit("player_beasts_max", "1");
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.list"), "Rex - wolf, loyalty 10, out, ridden"));
    CHECK(b.noted("Fang goes home"));
    b.limit("player_beasts_max", "0");
    b.reply("beastmaster.call Fang");
    b.limit("server_beasts_max", "1");
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.list"), "Rex - wolf, loyalty 10, out, ridden"));
    CHECK(b.out(1) == 1);
}

TEST_CASE("review: gear that fits neither the pack beast nor its owner is kept while the pack beast goes on with its bag") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    with_offers(b.r.api);
    write(b.data, "b 0x00000000000000aa packllama 0 0 Pack llama\nc 0x00000000000000aa 546 1 12 3\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.spawnable(1);
    REQUIRE(says(b.reply("beastmaster.pack"), "comes"));  // 1234
    bag_of(b, 1234, 5000);
    size_t n = b.r.fake.puts.size();
    b.seconds(1);
    REQUIRE(b.r.fake.puts.size() == n + 1);
    const EmfItemsRequest in = b.r.fake.puts[n];
    in.cb(kServer, in.entity, in.item, in.count, 0, in.user);  // the pack beast does not take it
    REQUIRE(b.r.fake.puts.size() == n + 2);
    const EmfItemsRequest own = b.r.fake.puts[n + 1];
    CHECK(own.entity == 1u);
    own.cb(kServer, own.entity, own.item, own.count, 0, own.user);  // nor does its owner's bag
    in_bag(b, 5000, 0, 0x111, 7);
    b.seconds(3);
    CHECK(says(b.saved(), "c 0x00000000000000aa 273 7 0 0"));
    CHECK(says(b.saved(), "c 0x00000000000000aa 546 1 12 3"));
}

TEST_CASE("review: the text of the mode names the beasts that fight in another one, five at most") {
    BeastRig b({{"collection_max", "16"}});
    std::string s;
    for (int i = 1; i <= 7; ++i) s += "b 0x00000000000000aa wolf 0 0 Fang" + std::to_string(i) + "x\nfm 0x00000000000000aa passive Fang" + std::to_string(i) + "x\n";
    write(b.data, s);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    CHECK(says(b.reply("beastmaster.mode"), "Fang5x (passive) and 2 more."));
    CHECK_FALSE(says(b.reply("beastmaster.mode passive"), " Not "));
}

// ---- a beast shared with friends (1.34, sharing.lua) ----
namespace {
// Player 1's Fang (wolf, loyalty 3, entity `fang`) out; player 2 stands beside it. Shared when `on`.
struct ShareRig : LimitRig {
    uint32_t fang;
    explicit ShareRig(bool on = true, const std::string& more = "", std::map<std::string, std::string> settings = {})
        : LimitRig(line(kA, "wolf", true, "Fang") + "y" + kA + "100 Fang\n" + more, std::move(settings)), fang(1234) {
        put(fang, 3);
        place(r.fake, 2, 4, 10, 0);
        if (on) REQUIRE(says(reply("beastmaster.share Fang"), "Fang is shared"));
        seconds(1);
    }
    void put(uint32_t id, double x) { place(r.fake, id, x, 10, 0); }
    void tell(const std::string& what, int rider = 2) {
        rides("tell " + std::to_string(fang) + " " + what + " - " + std::to_string(rider));
    }
    void friend_rides() {
        REQUIRE(says(two("ride"), "You climb on Fang"));
        rides("answer ok");
        tell("riding");
        seconds(1);
    }
    // The friend rides it 300 m off and gets off there.
    void left_far() {
        friend_rides();
        put(fang, 300);
        put(2, 301);
        seconds(2);
        tell("ended");
    }
    std::string list() { return reply("beastmaster.list"); }
};
}  // namespace

TEST_CASE("sharing: off at the start: another player can neither ride your beast nor give it an order") {
    ShareRig b(false);
    CHECK(b.two("ride") == "No beast of yours that can carry you is near.");
    CHECK(b.two("ride Fang") == "No such beast (/beastmaster list shows yours).");
    CHECK(b.two("stay") == "No beast of yours is out: call one first.");
    CHECK(b.two("stay Fang") == "No such beast (/beastmaster list shows yours).");
    CHECK_FALSE(says(b.rides(), "ride.begin"));
    CHECK_FALSE(says(b.list(), "shared"));
}

TEST_CASE("sharing: /beastmaster share, kept with the world; off again; a gift is not shared any more") {
    ShareRig b;
    CHECK(says(b.list(), "Fang - wolf, loyalty 5, out, shared"));
    b.seconds(2);
    CHECK(says(b.saved(), "sh 0x00000000000000aa Fang"));
    b.r.fake.session = 3;
    fire_load(1);
    b.seconds(2);
    CHECK(says(b.list(), ", shared"));
    CHECK(b.reply("beastmaster.share Fang off") == "Fang is yours alone again.");
    CHECK_FALSE(says(b.saved(), "sh "));
    CHECK(says(b.two("share Fang"), "No such beast"));
    b.reply("beastmaster.share Fang on");
    b.reply("beastmaster.gift Fang");
    CHECK(says(b.two("accept"), "Fang is yours now"));
    CHECK_FALSE(says(b.two("list"), "shared"));
}

TEST_CASE("sharing: a friend rides it, its owner hears it, and gets on only when they are off") {
    ShareRig b;
    b.friend_rides();
    CHECK(says(b.rides(), "ride.begin 1234 2 0.6"));
    CHECK(says(b.list(), "out, ridden, shared"));
    CHECK(b.noted(" rides Fang."));
    CHECK(b.reply("beastmaster.ride Fang") == "Somebody rides Fang now.");
    CHECK(b.reply("beastmaster.stay Fang") == "Somebody rides Fang now.");
    CHECK(b.two("ride") == "You get off Fang.");
    CHECK(says(b.rides(), "ride.end 1234"));
    b.tell("ended");
    b.seconds(1);
    CHECK_FALSE(says(b.list(), "stays"));  // its owner is near: it goes to them
    CHECK(says(b.reply("beastmaster.ride Fang"), "You climb on Fang"));
    CHECK(b.two("ride Fang") == "Somebody rides Fang now.");
}

TEST_CASE("sharing: the owner's rules hold for a friend too: not below loyalty 3; their own beast comes first") {
    ShareRig b(true, line(kB, "wolf", true, "Grey") + "y" + kB + "100 Grey\n");
    b.put(1235, 5);
    CHECK(says(b.two("ride"), "You climb on Grey"));
    b.two("ride");
    b.rides("tell 1235 ended - 2");
    b.reply("beastmaster.loyalty Fang 1");
    CHECK(b.two("ride Fang") == "Fang does not carry you yet: it needs loyalty 3. Fight together, or train it.");
}

TEST_CASE("sharing: a friend who gets off far from its owner finds it waiting there; it comes back once they are gone") {
    ShareRig b;
    b.left_far();
    b.seconds(3);
    CHECK(says(b.list(), "out, stays"));
    CHECK(b.told_two("Fang waits here for you."));
    CHECK(teleports_of(b.r.fake, 1234) == 0);
    CHECK(says(b.two("ride"), "You climb on Fang"));  // on again
    b.rides("answer ok");
    b.tell("riding");
    b.tell("ended");
    b.put(2, 420);  // and away on foot
    b.seconds(3);
    CHECK(b.noted("Fang comes back to you."));
    CHECK_FALSE(says(b.list(), "stays"));
    CHECK(teleports_of(b.r.fake, 1234) >= 1);
    CHECK(says(b.list(), "Fang - wolf, loyalty 5, out"));
}

TEST_CASE("sharing: the friend leaves the world: it comes back; the owner leaves: it is out of the world, and back with them") {
    ShareRig b;
    b.left_far();
    b.seconds(1);
    remove_entity(b.r.fake, 2);
    b.seconds(3);
    CHECK(b.noted("Fang comes back to you."));
    CHECK(teleports_of(b.r.fake, 1234) >= 1);

    ShareRig c;
    c.friend_rides();
    remove_entity(c.r.fake, 1);
    c.seconds(2);
    CHECK(contains(c.r.fake.destroyed, 1234));
    CHECK(says(c.saved(), "b 0x00000000000000aa wolf 0 1 Fang"));
}

TEST_CASE("sharing: a friend's Stay and Follow; no Guard, and with a beast of their own out only the one they look at") {
    ShareRig b(true, line(kB, "wolf", false, "Grey"));
    CHECK(b.two("guard") == "No beast of yours is out: call one first.");
    CHECK(b.two("stay") == "Fang stays here. Follow sends it back to its owner.");
    CHECK(says(b.list(), "out, stays"));
    CHECK(b.two("follow") == "Fang goes back to its owner.");
    CHECK(b.guards().back() == std::make_pair(1234u, 1u));
    CHECK(b.two("follow Fang") == "Fang follows its owner already.");
    REQUIRE(says(b.two("call Grey"), "comes"));
    b.put(1235, 9);
    CHECK(says(b.two("stay"), "Grey stays here"));
    CHECK_FALSE(says(b.list(), "stays"));
    b.look(2, 4, 10.5, 0, 270);  // at Fang
    CHECK(says(b.two("stay"), "Fang stays here"));
    b.put(2, 30);
    CHECK(says(b.two("stay Fang"), "Fang stays here"));
    b.put(2, 60);
    CHECK(says(b.two("stay Fang"), "No such beast"));
}

TEST_CASE("sharing: while it waits for a friend, its owner's building sends only their other beasts aside") {
    ShareRig b(true, line(kA, "boar", true, "Tusk"));
    b.left_far();
    b.seconds(1);
    component<ecs::ServerCursor>(b.r.fake, 1).currentBuildingItemInstance.itemId.value = 77;
    b.seconds(3);
    CHECK(contains(b.r.fake.destroyed, 1235));
    CHECK_FALSE(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("sharing: not shared any more: the friend on it gets off, and it comes back from where it waits") {
    ShareRig b;
    b.friend_rides();
    b.put(1234, 300);
    b.put(2, 301);
    b.reply("beastmaster.share Fang off");
    CHECK(says(b.rides(), "ride.end 1234"));
    b.tell("ended");
    b.seconds(4);
    CHECK_FALSE(says(b.list(), "stays"));
    CHECK(teleports_of(b.r.fake, 1234) >= 1);

    ShareRig c;
    c.left_far();
    c.seconds(1);
    REQUIRE(says(c.list(), "stays"));
    c.reply("beastmaster.share Fang off");
    CHECK_FALSE(says(c.list(), "stays"));
    CHECK(says(c.two("ride Fang"), "No such beast"));
}

TEST_CASE("sharing: a pack beast can be lent as a mount") {
    ShareRig b(false, line(kA, "packcamel", true, "Camel"));
    b.put(1235, 5);
    CHECK(b.two("ride") == "No beast of yours that can carry you is near.");
    b.reply("beastmaster.share Camel");
    CHECK(says(b.two("ride"), "You climb on Camel. Hold Sneak"));
}

TEST_CASE("sharing: inspect tells a friend what they may do") {
    ShareRig b;
    b.look(2, 4, 10.5, 0, 270);
    CHECK(says(b.two("inspect"), "Another player's wolf. It is shared: you may ride it and tell it to stay."));
    b.reply("beastmaster.share Fang off");
    CHECK_FALSE(says(b.two("inspect"), "shared"));
}

TEST_CASE("sharing: the button on a beast's card shares it, and again ends that") {
    BeastRig b;
    three_beasts(b);
    at_stable(b);
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Shared: no"));
    click(b, "share");
    CHECK(shows(shown(b), "Shared: yes"));
    CHECK(shows(shown(b), "Fang is shared: other players may tell it to Stay or Follow."));
    click(b, "share");
    CHECK(shows(shown(b), "Shared: no"));
    CHECK(shows(shown(b), "Fang is yours alone again."));
}

TEST_CASE("sharing: the wheel of a player beside a shared beast has Ride, and Stay or Follow") {
    ShareRig b(false, line(kB, "wolf", true, "Grey") + "y" + kB + "100 Grey\n");
    b.reply("beastmaster.dismiss Fang");
    b.put(1235, 2);  // the friend's, beside the host
    const auto on_wheel = [&b](const char* label) {
        b.r.fake.wheels.clear();
        press(b, VK_F3);
        REQUIRE(b.r.fake.wheels.size() == 1);
        return index_of(b.r.fake.wheels[0].items, label) >= 0;
    };
    CHECK_FALSE(on_wheel("Ride"));
    CHECK_FALSE(on_wheel("Stay"));
    b.two("share Grey");
    CHECK(on_wheel("Ride"));
    CHECK(on_wheel("Stay"));
    b.reply("beastmaster.stay");
    CHECK(on_wheel("Follow"));
    CHECK_FALSE(on_wheel("Stay"));
}

// ---- 1.34.0: out of the way (sidestep.lua) ----
namespace {
// `n` steps a tenth of a second apart.
void tenths(BeastRig& b, int n) {
    for (int i = 0; i < n; ++i) {
        b.r.fake.tick += 6;
        b.host->tick(kServer);
    }
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}
// Player `p`'s movement stick or keys (y: forward, x: right).
void stick(BeastRig& b, uint32_t p, float x, float y) {
    auto& s = live_of<ecs::PlayerInput>(b, p).fromClient.movementStick;
    s.x = x;
    s.y = y;
}
// Player 1 looks along +z; their wolf (entity 1234) follows them, at (x, 10, z).
void wolf_at(BeastRig& b, double x, double z) {
    b.look(1, 0, 11.5, 0, 0);
    b.reply("beastmaster.give wolf");
    out_at(b, "Wolf", 1234, x, z);
    b.seconds(1);
    place(b.r.fake, 1234, x, 10, z);
    b.r.fake.moves.clear();
    b.r.fake.teleports.clear();
}
}  // namespace

TEST_CASE("way: a beast in front of its owner who wants to walk goes behind them, at most every 5 s") {
    BeastRig b;
    wolf_at(b, 0, 1.2);
    tenths(b, 20);
    CHECK(b.r.fake.moves.empty());  // they stand: it may be there
    stick(b, 1, 0, 1);
    tenths(b, 3);
    CHECK(b.r.fake.moves.empty());  // just passing
    tenths(b, 4);
    REQUIRE(b.r.fake.moves.size() == 1u);
    CHECK(b.r.fake.moves[0].o.enemy == 1234u);
    REQUIRE(b.r.fake.moves[0].points.size() == 1u);
    CHECK(b.r.fake.moves[0].points[0].z < -4);  // well behind: it stops about 3 m short
    CHECK(teleports_of(b.r.fake, 1234) == 0u);
    place(b.r.fake, 1234, 0, 10, -2);  // it went
    tenths(b, 25);
    CHECK(teleports_of(b.r.fake, 1234) == 0u);
    place(b.r.fake, 1234, 0, 10, 1.2);  // in the way again, 3 s after
    tenths(b, 10);
    CHECK(b.r.fake.moves.size() == 1u);
    tenths(b, 25);
    CHECK(b.r.fake.moves.size() == 2u);
}

TEST_CASE("way: the keys count from where the camera looks; a beast beside or behind, far ahead, or running ahead is not in the way") {
    BeastRig b;
    wolf_at(b, 1.2, 0);  // to the right
    stick(b, 1, 0, 1);
    tenths(b, 15);
    CHECK(b.r.fake.moves.empty());
    place(b.r.fake, 1234, 0, 10, 3);
    tenths(b, 15);
    CHECK(b.r.fake.moves.empty());
    for (int i = 0; i < 15; ++i) {  // both run: it stays 1.2 m ahead
        place(b.r.fake, 1, 0, 10, 0.4 * i);
        place(b.r.fake, 1234, 0, 10, 0.4 * i + 1.2);
        tenths(b, 1);
    }
    CHECK(b.r.fake.moves.empty());
    place(b.r.fake, 1, 0, 10, 0);
    place(b.r.fake, 1234, 1.2, 10, 0);
    stick(b, 1, 1, 0);  // now to the right
    tenths(b, 7);
    REQUIRE(b.r.fake.moves.size() == 1u);
    CHECK(b.r.fake.moves[0].points[0].x < 0);
}

TEST_CASE("way: one that is still there after 1.5 s, or that cannot be sent, is put behind its owner") {
    for (const bool sent : {true, false}) {
        CAPTURE(sent);
        BeastRig b;
        if (!sent) b.edit_main("local wild_mod = require(\"wild\")\n", "emf.enemy_move = nil\n");
        wolf_at(b, 0, 1.2);
        stick(b, 1, 0, 1);
        tenths(b, 7);
        CHECK(b.r.fake.moves.size() == (sent ? 1u : 0u));
        if (sent) {
            CHECK(teleports_of(b.r.fake, 1234) == 0u);
            tenths(b, 16);
            CHECK(b.r.fake.move_cancels.size() == 1u);
        }
        REQUIRE(teleports_of(b.r.fake, 1234) == 1u);
        const auto g = b.guards();
        REQUIRE_FALSE(g.empty());
        CHECK(g.back() == std::make_pair(1234u, 1u));  // it follows again
    }
}

TEST_CASE("way: not with the setting off, after a hit, or under an order; one lying down gets up first") {
    BeastRig b;
    armed(b, 1234);
    wolf_at(b, 0, 1.2);
    b.r.fake.settings["beastmaster.out_of_way"] = "false";
    stick(b, 1, 0, 1);
    tenths(b, 10);
    CHECK(b.r.fake.moves.empty());
    b.r.fake.settings["beastmaster.out_of_way"] = "1";
    creature(b, 70, 0, 20, kSkeletonFoe);
    b.reply("beastmaster.mode passive");  // or it goes for what hit its owner
    deliver(b.r.fake, "HitEvent", hit(70, 1, -5));
    tenths(b, 40);
    CHECK(b.r.fake.moves.empty());
    tenths(b, 25);
    CHECK(b.r.fake.moves.size() == 1u);
    place(b.r.fake, 1234, 0, 10, 1.2);
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(says(b.reply("beastmaster.attack"), "attack"));
    REQUIRE(ordered(b, 1234) == 70u);
    tenths(b, 70);
    CHECK(b.r.fake.moves.size() == 1u);
}

TEST_CASE("way: a beast on Stay goes only when its owner really pushes against it, and keeps its post") {
    BeastRig b;
    wolf_at(b, 0, 1.2);
    REQUIRE(says(b.reply("beastmaster.stay Wolf"), "stays here"));
    b.seconds(1);
    b.r.fake.moves.clear();
    stick(b, 1, 0, 1);
    for (int i = 0; i < 9; ++i) {  // they get on: it is no wall
        place(b.r.fake, 1, 0, 10, 0.1 * i);
        tenths(b, 1);
    }
    CHECK(b.r.fake.moves.empty());
    stick(b, 1, 0, 0);
    tenths(b, 3);
    place(b.r.fake, 1, 0, 10, 0);
    tenths(b, 10);
    CHECK(b.r.fake.moves.empty());
    stick(b, 1, 0, 1);
    tenths(b, 6);
    CHECK(b.r.fake.moves.empty());  // not at once
    tenths(b, 5);
    CHECK(b.r.fake.moves.size() == 1u);
    CHECK(says(b.reply("beastmaster.list"), "stays"));
}

TEST_CASE("way: a beast does not lie down in a narrow place its owner came through; elsewhere it does") {
    for (const bool narrow : {true, false}) {
        CAPTURE(narrow);
        RollRig b;
        b.roll(0.0);
        b.reply("beastmaster.give wolf");
        roaming(b, "Wolf", 1234, 0, -3);
        for (int i = 0; i <= 6; ++i) {  // they walk along z, through where it will be
            place(b.r.fake, 1, 0, 10, -6 + i);
            b.seconds(1);
        }
        place(b.r.fake, 1234, 0, 10, -3);
        for (int i = 0; i < 14 && b.r.fake.paths.empty(); ++i) b.seconds(1);
        REQUIRE(b.r.fake.paths.size() == 1u);
        CHECK(b.r.fake.paths[0].q.width == 1.0f);
        CHECK(awake(b, 1234));  // not before the answer
        EmfPathResult res{};
        res.size = sizeof res;
        res.status = narrow ? EMF_PATH_NO_PATH : EMF_PATH_FOUND;
        res.reaches = narrow ? 0 : 1;
        res.length = 4;
        EmfPathPoint pts[2] = {};
        res.count = narrow ? 0 : 2;
        b.r.fake.paths[0].cb(kServer, 1, &res, pts, b.r.fake.paths[0].user);
        b.seconds(2);
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
        CHECK(asleep(b, 1234) != narrow);
    }
}

// ---- 1.34.0: the whistle (whistle.lua) ----
TEST_CASE("whistle: the beasts out come at once, an Attack order ends; its key is one the game leaves free") {
    const std::string key = game_bindings::manifest_default("mods/beastmaster/mod.json", "whistle_key");
    CHECK_FALSE(key.empty());
    CHECK_FALSE(game_bindings::is_game_key(key));
    BeastRig b;
    wolf_at(b, 0, 12);
    armed(b, 1234);
    creature(b, 70, 0, 20, kSkeletonFoe);
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(says(b.reply("beastmaster.attack"), "attack"));
    REQUIRE(ordered(b, 1234) == 70u);
    const size_t before = b.guards().size();
    press(b, VK_MULTIPLY);
    CHECK(b.noted("You whistle: Wolf comes to you."));
    CHECK(ordered(b, 1234) != 70u);
    CHECK_FALSE(held(b, 1234));
    const auto g = b.guards();
    REQUIRE(g.size() > before);
    CHECK(g.back() == std::make_pair(1234u, 1u));
    CHECK(teleports_of(b.r.fake, 1234) == 0u);
}

TEST_CASE("whistle: one far away is put beside its owner; one on Stay or Guard keeps its post and the message says so") {
    BeastRig b({{"call_cooldown_s", "0"}});
    CHECK(b.reply("beastmaster.whistle") == "No beast of yours is out: call one first.");
    b.seconds(3);
    wolf_at(b, 0, 40);
    CHECK(b.reply("beastmaster.whistle") == "You whistle: Wolf comes to you.");
    CHECK(teleports_of(b.r.fake, 1234) == 1u);
    CHECK(b.reply("beastmaster.whistle") == "You whistled a moment ago.");
    place(b.r.fake, 1234, 0, 10, 4);
    b.seconds(3);
    REQUIRE(says(b.reply("beastmaster.stay Wolf"), "stays here"));
    CHECK(b.reply("beastmaster.whistle") == "Wolf keeps its spot (Stay or Guard): tell it to Follow first.");
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1235, 0, 6);
    b.seconds(3);
    CHECK(b.reply("beastmaster.whistle") == "You whistle: Boar comes to you. Wolf keeps its spot (Stay or Guard).");
    CHECK(says(b.reply("beastmaster.list"), "stays"));
}

TEST_CASE("whistle: an aggressive beast hunts nothing for 5 s after it; Attack ends that at once") {
    BeastRig b;
    wolf_at(b, 0, 3);
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    creature(b, 70, 0, 10, kSkeletonFoe);
    b.seconds(2);
    REQUIRE(ordered(b, 1234) == 70u);
    b.reply("beastmaster.whistle");
    b.seconds(3);
    CHECK(ordered(b, 1234) != 70u);
    b.look(1, 0, 10.5, 0, 0);
    b.reply("beastmaster.attack");
    CHECK(ordered(b, 1234) == 70u);
    b.reply("beastmaster.whistle");
    CHECK(ordered(b, 1234) != 70u);
    b.seconds(7);
    CHECK(ordered(b, 1234) == 70u);  // as before
}

TEST_CASE("whistle: it is on both wheels") {
    BeastRig b;
    ring_wheel(b);
    wolf_out(b);
    b.seconds(1);
    press(b, VK_F3);
    CHECK(says(b.reply("beastmaster.tree"), "|Whistle"));
    b.reply("beastmaster.tree_pick Whistle");
    b.seconds(1);
    CHECK(b.noted("You whistle: Wolf comes to you."));
}

TEST_CASE("whistle net: a joined player's key is a message; the server whistles for that player only, once in 2 s") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    take_sent(b, 0);
    press_client(b, VK_MULTIPLY);
    const auto up = sent_up(b);
    REQUIRE(up.size() == 1u);
    CHECK(says(up[0], "\"whistle\""));
}

TEST_CASE("whistle net: the server whistles for the player who sent it, whatever the message says, and once in 2 s") {
    BeastRig b({{"call_cooldown_s", "0"}}, true);
    write(b.data, "b 0x00000000000000bb wolf 0 1 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    next_beast(b, 1234);
    b.seconds(1);
    b.reply("beastmaster.give wolf");
    out_at(b, "Wolf", 1235, 0, 40);
    place(b.r.fake, 1234, 30, 10, 40);
    b.r.fake.teleports.clear();
    b.r.fake.net_sent.clear();
    for (int i = 0; i < 5; ++i) from_player(b, 2, 0xBB, "{\"t\":\"whistle\",\"account\":\"0xaa\",\"beast\":7}");
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(teleports_of(b.r.fake, 1234) == 1u);
    CHECK(teleports_of(b.r.fake, 1235) == 0u);
    size_t said = 0;
    for (const auto& [player, text] : b.r.fake.tells)
        if (player == 2 && says(text, "You whistle: Grey comes")) ++said;
    for (const auto& m : sent_to(b, 2))
        if (says(m, "You whistle: Grey comes")) ++said;
    CHECK(said == 1u);
}

// ---- 1.36.0: the texts in the player's language (words.lua) ----
TEST_CASE("words: the whistle answers in the game's language where languages/ has it; a broken file leaves the mod running") {
    BeastRig b({{"call_cooldown_s", "0"}});  // the fake's game is German
    std::string file, first, second;
    SUBCASE("German") {
        file = "en: No beast of yours is out: call one first.\nto: Kein Tier.\n"
               "en: You whistle: {names} come to you.\none: {names} kommt.\nmany: {names} kommen.\n";
        first = "Kein Tier.";
        second = "Wolf kommt.";
    }
    SUBCASE("broken") {
        file = "en: No beast of yours is out: call one first.\nto: {what}\n\xff\xfe{}%\nto\n";
        first = "No beast of yours is out: call one first.";
        second = "You whistle: Wolf comes to you.";
    }
    std::filesystem::create_directories(std::filesystem::path(b.folder) / "languages");
    write(b.folder + L"\\languages\\de.txt", file);
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");  // a language file is read once a load
    CHECK(b.reply("beastmaster.whistle") == first);
    CHECK(b.reply("beastmaster.whistle", 2, 0xBB) == "No beast of yours is out: call one first.");  // not known: English
    b.seconds(3);
    b.reply("beastmaster.give wolf");
    out_at(b, "Wolf", 1234, 0, 5);
    CHECK(b.reply("beastmaster.whistle") == second);
    CHECK(b.host->status(b.id) == "running");
}

// ---- 1.34.0: sneaking together (quiet.lua) ----
namespace {
void sneak(BeastRig& b, uint32_t p, bool on) { component<ecs::Actor>(b.r.fake, p).currentState = on ? 1ull << 21 : 0; }
}  // namespace

TEST_CASE("quiet: while its owner sneaks an aggressive beast hunts nothing and the beast line says so; standing up ends it") {
    BeastRig b;
    wolf_at(b, 0, 3);
    armed(b, 1234);
    b.reply("beastmaster.mode aggressive");
    sneak(b, 1, true);
    b.seconds(2);
    creature(b, 70, 0, 10, kSkeletonFoe);
    b.seconds(3);
    CHECK(ordered(b, 1234) != 70u);
    CHECK(says(b.hud("out"), "Wolf (quiet)"));
    sneak(b, 1, false);
    b.seconds(2);
    CHECK(ordered(b, 1234) == 70u);
    CHECK(says(b.hud("out"), "Wolf (out)"));
    sneak(b, 1, true);  // and sneaking ends a hunt
    b.seconds(2);
    CHECK(ordered(b, 1234) != 70u);
    b.r.fake.settings["beastmaster.sneak_quiet"] = "false";
    b.seconds(2);
    CHECK(ordered(b, 1234) == 70u);
}

TEST_CASE("quiet: the owner's strike, a hit on them, or Attack ends it; it comes back 10 s after the last hit") {
    for (const int how : {0, 1, 2}) {
        CAPTURE(how);
        BeastRig b;
        wolf_at(b, 0, 3);
        armed(b, 1234);
        b.reply("beastmaster.mode aggressive");
        sneak(b, 1, true);
        b.seconds(2);
        creature(b, 70, 0, 10, kSkeletonFoe);
        b.seconds(1);
        REQUIRE(ordered(b, 1234) != 70u);
        if (how == 0) deliver(b.r.fake, "HitEvent", hit(1, 70, -5));
        if (how == 1) deliver(b.r.fake, "HitEvent", hit(70, 1, -5));
        if (how == 2) {
            b.look(1, 0, 10.5, 0, 0);
            b.reply("beastmaster.attack");
        }
        b.seconds(2);
        CHECK(ordered(b, 1234) == 70u);
        CHECK(says(b.hud("out"), "Wolf (out)"));
        b.seconds(12);
        CHECK(says(b.hud("out"), "Wolf (quiet)"));
    }
}

TEST_CASE("quiet: sneaking is read with what the running action sets and clears; another player's sneaking changes nothing") {
    BeastRig b;
    wolf_at(b, 0, 3);
    sneak(b, 2, true);
    b.seconds(2);
    CHECK(says(b.hud("out"), "Wolf (out)"));
    sneak(b, 1, true);
    auto& a = live_of<ecs::Actor>(b, 1);
    a.currentState |= 1ull << 63;  // the highest bit is no trouble
    b.seconds(2);
    CHECK(says(b.hud("out"), "Wolf (quiet)"));
    auto& run = live_of<ecs::Actor>(b, 1).currentAction.playbackContext;
    run.unsetStateMask = 1ull << 21;
    b.seconds(2);
    CHECK(says(b.hud("out"), "Wolf (quiet)"));  // nothing runs
    std::memset(&live_of<ecs::Actor>(b, 1).currentAction.playbackContext.state, 1, 1);
    b.seconds(2);
    CHECK(says(b.hud("out"), "Wolf (out)"));
}

// ---- 1.34.0: a treat shortens the rest (care.lua) ----
TEST_CASE("care: a treat halves the rest left of a fallen beast, twice a fall; the count is kept, and the tip says so") {
    CareRig b;
    write(b.data, "b 0x00000000000000aa wolf 400 0 Wolf\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    auto left = [&b] {
        std::smatch m;
        const std::string s = b.saved();
        REQUIRE_MESSAGE(std::regex_search(s, m, std::regex("b 0x00000000000000aa wolf ([0-9]+) ")), s);
        return std::stoi(m[1]);
    };
    b.reply("beastmaster.treat Wolf");
    b.paid(kLeanMeat, 1);
    CHECK(b.noted("Wolf liked that: it rests only 3:"));
    CHECK(left() <= 200);
    CHECK(left() >= 190);
    CHECK(says(b.saved(), "rt 0x00000000000000aa 1 Wolf"));
    const std::string s = b.saved();
    write(b.data, s);
    b.r.fake.session = 3;
    fire_load(1);  // loaded again: one is left
    b.seconds(1);
    b.reply("beastmaster.treat Wolf");
    b.paid(kLeanMeat, 1);
    CHECK(left() <= 100);
    const size_t takes = b.r.fake.takes.size();
    CHECK(says(b.reply("beastmaster.treat Wolf"), "Wolf had 2 treats since it fell: let it rest now."));
    CHECK(b.r.fake.takes.size() == takes);  // and nothing is taken for it
    b.seconds(105);
    CHECK_FALSE(says(b.saved(), "rt "));
}

TEST_CASE("care: the bag without a treat leaves the rest as it is") {
    CareRig b;
    write(b.data, "b 0x00000000000000aa wolf 400 0 Wolf\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    b.reply("beastmaster.treat Wolf");
    b.paid(kLeanMeat, 1, false);
    CHECK_FALSE(says(b.saved(), "rt "));
    CHECK_FALSE(b.noted("it rests only"));
}

// ---- a new player's first hour (1.34) ----
namespace {
constexpr const char* kNewStable = "Your world has a stable now: only active beasts can be called, as many as you have slots. "
                                   "Press E at the stable to choose them.";
// Player 1's Fang, Tusk and Rex (two active slots), before the world's first stable; a base at (0, 0).
void before_a_stable(BeastRig& b) {
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\n"
                  "b 0x00000000000000aa hound 0 0 Rex\n");
    b.r.fake.session = 2;
    fire_load(1);
    flame_altar(b, 900, 0, 0);
}
bool ruled(BeastRig& b) {
    b.seconds(1);
    return b.saved().find("s 1") != std::string::npos;
}
}  // namespace

TEST_CASE("first hour: loyalty 2 tells how to get a stable while the world has none, and no longer once it has one") {
    for (const bool stable : {false, true}) {
        CAPTURE(stable);
        BeastRig b;
        write(b.data, std::string("b 0x00000000000000aa wolf 0 0 Fang\ny 0x00000000000000aa 9 Fang\n") + (stable ? "a 0x00000000000000aa Fang\ns 1\n" : ""));
        b.r.fake.session = 2;
        fire_load(1);
        b.seconds(1);
        next_beast(b, 1234);
        REQUIRE(has(b.reply("beastmaster.call Fang"), "comes"));
        creature(b, 100, 0, 10, kSkeletonFoe);
        deliver(b.r.fake, "HitEvent", hit_event(1234, 100));
        deliver(b.r.fake, "EntityDiedEvent", died_event(100));
        b.seconds(1);
        CHECK(noted(b, "Fang reached loyalty 2: a talent point to spend at a stable."));
        CHECK(noted(b, "at a stable. Build an animal bed (the straw bed for farm animals) in your base for one.") == !stable);
    }
}

TEST_CASE("first hour: the first kind in the journal says where the journal is, the next one does not") {
    BeastRig b;
    tame_wolf(b);
    CHECK(noted(b, "New in your journal: 1 of "));
    CHECK(noted(b, " kinds (/beastmaster journal)."));
    b.r.fake.notes.clear();
    b.beast(51, kBoarGraph, 0, 5, kWildBeast, 20, 100);
    b.reply("beastmaster.tame");
    b.seconds(4);
    CHECK(noted(b, "New in your journal: 2 of "));
    CHECK_FALSE(noted(b, "/beastmaster journal"));
}

TEST_CASE("first hour: an animal bed in the base changes nothing until its E prompt is opened; then the players present hear once what changed") {
    BeastRig b;
    with_offers(b.r.api);
    before_a_stable(b);
    stable_prop(b, 950, 3, 10, 0);
    b.seconds(65);
    CHECK_FALSE(ruled(b));
    CHECK_FALSE(noted(b, kNewStable));
    b.spawnable(1);
    CHECK(b.reply("beastmaster.call Rex").find("comes") != std::string::npos);  // any beast, as before
    CHECK(has(b.reply("beastmaster.stable list"), "press E at one"));
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    const int hint = index_of(b.r.fake.wheels[0].items, "Stable: animal bed");  // still on the wheel
    REQUIRE(hint >= 0);
    b.r.fake.wheels[0].cb(kClient, hint, b.r.fake.wheels[0].user);
    b.seconds(1);
    CHECK(noted(b, "Press E at your animal bed to use it as a stable"));
    REQUIRE(last_offer(b, 950) != nullptr);  // the prompt is there without the beasts pack
    const Fake::Off o = *last_offer(b, 950);
    o.cb(kServer, 1, 950, o.user);
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(ruled(b));
    CHECK(noted(b, kNewStable));
    CHECK(told(b, 2, kNewStable));
    CHECK(b.saved().find("a 0x00000000000000aa Rex") != std::string::npos);  // the one out
    b.r.fake.notes.clear();
    b.seconds(65);
    CHECK_FALSE(noted(b, kNewStable));
}

TEST_CASE("first hour: the beasts pack's Stable switches the stable's rules on by itself; its Training Grounds does not") {
    for (const char* model : {kOwnStableModel, kLargeOwnStableModel}) {
        BeastRig b;
        before_a_stable(b);
        stable_prop(b, 950, 5, 10, 0, model);
        b.seconds(32);
        CHECK(ruled(b));
        CHECK(noted(b, kNewStable));
    }
    BeastRig c;
    before_a_stable(c);
    stable_prop(c, 950, 5, 10, 0, "bb3549a0-5088-4c3b-8057-3a7e48a59ad6");
    c.seconds(32);
    CHECK_FALSE(ruled(c));
}

TEST_CASE("first hour: a world that has the stable's rules keeps them with only an animal bed, and says nothing") {
    BeastRig b;
    three_beasts(b);
    flame_altar(b, 900, 0, 0);
    stable_prop(b, 950, 5, 10, 0);
    b.seconds(65);
    CHECK(ruled(b));
    CHECK_FALSE(noted(b, kNewStable));
    CHECK(has(b.reply("beastmaster.call Rex"), "Rex is in the stable"));
}

TEST_CASE("first hour: the host marking an animal bed, or a joined player using it by chat, switches the stable's rules on") {
    BeastRig b;
    before_a_stable(b);
    stable_prop(b, 950, 0, 10, 3);
    b.look(1, 0, 11.5, 0, 0);
    b.seconds(32);
    REQUIRE_FALSE(ruled(b));
    CHECK(b.reply("beastmaster.stable mark") == "Marked: your animal bed is a stable now.");
    CHECK(ruled(b));
    CHECK(b.reply("beastmaster.stable mark") == "That is a stable already.");
    BeastRig c;
    write(c.data, "b 0x00000000000000bb wolf 0 0 Grey\n");
    c.r.fake.session = 2;
    fire_load(1);
    flame_altar(c, 900, 30, 0);
    stable_prop(c, 961, 33, 10, 0);
    c.seconds(32);
    REQUIRE_FALSE(ruled(c));
    c.reply("beastmaster.store Grey", 2, 0xBB);
    CHECK(ruled(c));
    CHECK(told(c, 2, kNewStable));
}

TEST_CASE("first hour: a joined player whose game shows the window switches the rules on by opening it at a bed they reported") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    write(b.data, "b 0x00000000000000bb wolf 0 0 Grey\n");
    b.r.fake.session = 2;
    fire_load(1);
    flame_altar(b, 900, 30, 0);
    stable_prop(b, 960, 33, 10, 0, nullptr);
    b.seconds(31);
    from_player(b, 2, 0xBB, report_of(kStableModel, 33, 10, 0));
    b.seconds(31);
    REQUIRE_FALSE(ruled(b));
    REQUIRE(last_offer(b, 960) != nullptr);
    const Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 2, 960, o.user);
    CHECK(ruled(b));
}

namespace {
// A wild wolf 5 m in front of player 1, who has had no beast; the game's Health storage of it: [0] health, [1] its minimum.
ecs::Health& first_wolf(BeastRig& b, int32_t cur = 100) {
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, cur, 100);
    return component<ecs::Health>(b.r.fake, 50);
}
void hit(BeastRig& b, uint32_t source, int32_t left) {
    b.r.fake.attrs[{50, EMF_ATTR_HEALTH}] = left;
    deliver(b.r.fake, "HitEvent", hit_event(source, 50));
}
const std::map<std::string, std::string> kFirst = {{"first_tame", "1"}};
}  // namespace

TEST_CASE("first beast: near a player who never had one a wild wolf cannot fall under 5 % health; that ends 12 s after it got there") {
    BeastRig b(kFirst);
    ecs::Health& h = first_wolf(b);
    b.seconds(2);
    CHECK(h.dataStorage[1] == 5);
    b.seconds(60);
    CHECK(h.dataStorage[1] == 5);  // nobody beat it down yet
    hit(b, 1, 5);
    b.seconds(1);
    CHECK(noted(b, "The wolf is beaten: stop hitting it, hold F3 and choose Tame. For 12 s it cannot fall."));
    CHECK(h.dataStorage[1] == 5);
    b.r.fake.notes.clear();
    b.seconds(14);
    CHECK(h.dataStorage[1] == 0);  // it can fall now
    b.seconds(120);
    CHECK(h.dataStorage[1] == 0);  // never again for this one
    CHECK_FALSE(noted(b, "is beaten"));
}

TEST_CASE("first beast: the wolf held at a sliver is tamed as ever, and keeps no minimum health after its 5 s") {
    BeastRig b(kFirst);
    ecs::Health& h = first_wolf(b);
    b.seconds(2);
    hit(b, 1, 5);
    b.seconds(1);
    REQUIRE(b.reply("beastmaster.tame").find("Taming") != std::string::npos);
    b.seconds(4);
    REQUIRE(noted(b, "You tamed a wolf"));
    CHECK(h.dataStorage[1] == 50);
    b.seconds(8);
    CHECK(h.dataStorage[1] == 0);
}

TEST_CASE("first beast: no help out of range, for a boss, a rat, after another player's hit, after a first beast, or with the setting off") {
    SUBCASE("the player walks away") {
        BeastRig b(kFirst);
        ecs::Health& h = first_wolf(b);
        b.seconds(2);
        REQUIRE(h.dataStorage[1] == 5);
        place(b.r.fake, 1, 0, 10, -10);
        b.seconds(2);
        CHECK(h.dataStorage[1] == 0);
    }
    SUBCASE("a boss") {
        BeastRig b(kFirst);
        ecs::Health& h = first_wolf(b);
        component<ecs::BossHealthBar>(b.r.fake, 50);
        b.seconds(2);
        CHECK(h.dataStorage[1] == 0);
    }
    SUBCASE("a rat") {
        BeastRig b(kFirst);
        b.beast(50, "57a2f080-1f1e-4d18-8170-2d80b756fe56", 0, 5, kWildBeast, 100, 100);
        auto& h = component<ecs::Health>(b.r.fake, 50);
        b.seconds(2);
        CHECK(h.dataStorage[1] == 0);
    }
    SUBCASE("someone else fights it") {
        BeastRig b(kFirst);
        b.reply("beastmaster.give wolf", 2, 0xBB);
        write(b.data, "b 0x00000000000000bb wolf 0 0 Grey\n");
        b.r.fake.session = 2;
        fire_load(1);
        ecs::Health& h = first_wolf(b);
        b.seconds(2);
        REQUIRE(h.dataStorage[1] == 5);
        hit(b, 2, 60);
        CHECK(h.dataStorage[1] == 0);
        b.seconds(5);
        CHECK(h.dataStorage[1] == 0);
    }
    SUBCASE("a beast before; a pack beast is none") {
        BeastRig b(kFirst);
        b.reply("beastmaster.give packllama");
        ecs::Health& h = first_wolf(b);
        b.seconds(2);
        CHECK(h.dataStorage[1] == 5);
        b.reply("beastmaster.give wolf");
        b.seconds(2);
        CHECK(h.dataStorage[1] == 0);
    }
    SUBCASE("off") {
        BeastRig b;
        ecs::Health& h = first_wolf(b);
        b.seconds(2);
        CHECK(h.dataStorage[1] == 0);
    }
}

TEST_CASE("first beast: one beast at a time is held, and none for a minute after") {
    BeastRig b(kFirst);
    first_wolf(b);
    b.beast(51, kWolfGraph, 3, 4, kWildBeast, 100, 100);
    component<ecs::Health>(b.r.fake, 51);
    b.seconds(2);
    CHECK(live_of<ecs::Health>(b, 51).dataStorage[1] == 5);
    hit(b, 1, 5);
    b.seconds(2);
    CHECK(live_of<ecs::Health>(b, 50).dataStorage[1] == 5);
    CHECK(live_of<ecs::Health>(b, 51).dataStorage[1] == 0);  // its pack can be beaten off
    b.seconds(40);
    CHECK(live_of<ecs::Health>(b, 51).dataStorage[1] == 0);
    b.seconds(40);
    CHECK(live_of<ecs::Health>(b, 51).dataStorage[1] == 5);
}

TEST_CASE("first beast: the feeding window is three times as long until the first beast") {
    for (const bool help : {true, false}) {
        BeastRig b({{"first_tame", help ? "1" : "0"}});
        b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
        first_wolf(b);
        b.reply("beastmaster.feed");
        REQUIRE(b.r.fake.takes.size() == 1u);
        const EmfItemsRequest t = b.r.fake.takes.back();
        t.cb(kServer, t.entity, t.item, t.count, 1, t.user);
        b.seconds(20);  // the setting: 10 s
        CHECK(noted(b, "lost interest") != help);
        b.seconds(15);
        CHECK(noted(b, "lost interest"));
    }
}

TEST_CASE("where is it: a beast the game took for itself is said to be at home, once, with what brings it back") {
    BeastRig b;
    wolf_out(b);
    b.seconds(1);
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(6);
    b.seconds(5);
    size_t n = 0;
    for (const auto& t : b.r.fake.notes) n += t.find("Wolf is at home: it lost its way to you. Call it again.") != std::string::npos;
    CHECK(n == 1u);
}

TEST_CASE("where is it: a beast out that the game will not bring says so in the line, and once why") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 1 Fang\n");
    b.r.fake.session = 2;
    b.r.fake.spawn_fails = true;
    fire_load(1);
    b.seconds(20);
    CHECK(b.hud("out") == "Beasts (defending): Fang (on its way)");
    size_t n = 0;
    for (const auto& t : b.r.fake.notes) n += t.find("Fang cannot come to you here. It keeps trying while you walk on.") != std::string::npos;
    CHECK(n == 1u);
    b.r.fake.spawn_fails = false;
    b.spawnable(1);
    b.seconds(3);
    CHECK(b.hud("out") == "Beasts (defending): Fang (out)");
}

TEST_CASE("where is it: a joined player's line says a beast is on its way; anything but true there is left out") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    from_server(b, R"({"t":"line","head":"Beasts: ","parts":[{"name":"Grey","state":"out","coming":true},)"
                   R"({"name":"Tusk","state":"out","coming":"x"}]})");
    client_steps(b, 181);
    CHECK(b.hud("out") == "Beasts: Grey (on its way), Tusk (out)");
}

TEST_CASE("where is it: a fallen beast that does not come back by itself is said to need a call") {
    BeastRig b({{"back_after_rest", "false"}});
    wolf_out(b);
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    b.seconds(2);
    CHECK(noted(b, "Call it again then."));
}

namespace {
constexpr const char* kPartsMissing = "Not installed or switched off:";
size_t parts_told(BeastRig& b) {
    size_t n = 0;
    for (const auto& t : b.r.fake.notes) n += t.find(kPartsMissing) != std::string::npos;
    return n;
}
}  // namespace

TEST_CASE("missing parts: the host hears once in a world which packs are not there and what they give, over a reload too") {
    BeastRig b({{"tips", "1"}});
    b.seconds(40);
    CHECK(parts_told(b) == 1u);
    CHECK(noted(b, "Not installed or switched off: the beasts pack (a Stable, Training Grounds and Breeding Den to build, wild aurochs and "
                   "snakes) and the wilds pack (foxes, big cats and more in the wild, pack beasts). They are in "
                   "Beastmaster's download; the rest works without them."));
    CHECK(b.saved().find("mp 1") != std::string::npos);
    CHECK(told(b, 2, kPartsMissing) == false);  // the host's to install
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(40);
    CHECK(parts_told(b) == 1u);
}

TEST_CASE("missing parts: nothing is said with the packs there, for what the settings leave out, or with the tips off") {
    BeastRig all({{"tips", "1"}}, false, false);
    all.r.fake.item_names[kStableItem] = "Prop_Beastmaster_Stable";
    all.r.fake.item_names[0x5AB1E1u] = "Item_Beastmaster_Llama_Harness";
    fire_load(1);
    all.seconds(40);
    CHECK(parts_told(all) == 0u);
    CHECK(all.saved().find("mp ") == std::string::npos);
    BeastRig some({{"tips", "1"}, {"wild_replace_pct", "0"}});
    some.seconds(40);
    CHECK(noted(some, "Not installed or switched off: the beasts pack ("));
    CHECK_FALSE(noted(some, "the wilds pack"));
    BeastRig off;
    off.seconds(40);
    CHECK(parts_told(off) == 0u);
}

TEST_CASE("missing parts: on a dedicated server the first player there hears it; an older mod's save line stays readable") {
    BeastRig b({{"tips", "1"}}, false, false);
    b.r.api.local_player = []() -> uint32_t { return 0; };
    fire_load(1);
    b.seconds(40);
    size_t n = 0;
    for (const auto& [p, text] : b.r.fake.tells) n += text.find(kPartsMissing) != std::string::npos;
    CHECK(n == 1u);
}

TEST_CASE("missing parts: on Kiln, with riding on, the Rides mod is asked for too") {
    for (const bool there : {false, true}) {
        RideRig b({{"tips", "1"}});
        if (!there) b.rides("absent");
        b.seconds(40);
        CHECK(noted(b, "Beastmaster Rides (riding your beasts)") == !there);
    }
}

TEST_CASE("saving: a step whose later part fails (the host pauses the mod) still saves what its earlier parts changed") {
    BeastRig b;
    write(b.data, "b 0x00000000000000aa wolf 0 0 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    REQUIRE_FALSE(says(b.saved(), "mp 1"));
    extra_species(b, "local perf = require('perf'); local real = perf.run\n"
                     "perf.run = function(name, fn, o, ...)\n"
                     "  if name == 'missing parts' then o.told = 1; o.env.save() end\n"
                     "  if name == 'hud' then error('broken') end\n"
                     "  return real(name, fn, o, ...)\nend\nreturn {}\n");
    CHECK(says(b.host->status(b.id), "broken"));
    CHECK(says(b.saved(), "mp 1"));
    CHECK(says(b.saved(), "b 0x00000000000000aa wolf 0 0 Fang"));
}

// ---- where the features of 1.34 touch each other ----
namespace {
void add_third(BeastRig& b, double x) {
    add_player(b.r.fake, 3, 0xCC, x, 10, 0);
    add_entity(b.r.fake, 3);
    building(b.r.fake, 3, true);
}
}  // namespace

TEST_CASE("sharing: a beast told to wait for a friend stays when a third player builds near its owner") {
    ShareRig b;
    b.left_far();
    REQUIRE(told(b, 2, "Fang waits here for you"));
    b.seconds(1);
    REQUIRE_FALSE(contains(b.r.fake.destroyed, 1234));
    add_third(b, 5);
    b.seconds(4);
    CHECK_FALSE(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("sharing: a beast waiting for a friend stays with the owner's beasts sent aside by command") {
    ShareRig b;
    b.left_far();
    b.seconds(1);
    b.reply("beastmaster.aside");
    b.seconds(3);
    CHECK_FALSE(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("sharing: a friend gets off far away while a player builds near the owner: told that it waits, it does") {
    ShareRig b;
    b.friend_rides();
    b.put(1234, 300);
    b.put(2, 301);
    add_third(b, 5);
    b.seconds(4);
    REQUIRE_FALSE(contains(b.r.fake.destroyed, 1234));
    b.tell("ended");
    REQUIRE(told(b, 2, "Fang waits here for you"));
    b.seconds(2);
    CHECK_FALSE(contains(b.r.fake.destroyed, 1234));
}

TEST_CASE("sharing: the owner whistles while a friend rides their beast: not told that they ride it") {
    ShareRig b;
    b.friend_rides();
    const std::string said = b.reply("beastmaster.whistle");
    CHECK_FALSE(says(said, "You are riding"));
}

TEST_CASE("remote: a joined player's window with the biggest stable the settings allow") {
    int stored = 0;
    SUBCASE("12 (the defaults with 4 milestones)") { stored = 12; }
    SUBCASE("16 (collection_max alone)") { stored = 16; }
    SUBCASE("24 (16 and 2 places from each of 4 milestones)") { stored = 24; }
    LookRig b(true, {{"breeding", "1"}, {"natures", "1"}, {"happiness", "1"}, {"armour", "1"}, {"abilities", "1"}, {"tactics", "1"},
                     {"collection_max", "16"}, {"milestone_places", "2"}});
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    std::string data = "b 0x00000000000000aa wolf 0 0 Fang\na 0x00000000000000aa Fang\n";
    const std::string bb = " 0x00000000000000bb ";
    for (int i = 0; i < stored + 4; ++i) {
        const std::string name = "Bartholomew-the-" + std::to_string(1000 + i);
        data += "b" + bb + (i % 2 ? "white_wolf" : "stormcrest") + " 0 0 " + name + "\ny" + bb + "100 " + name + "\nn" + bb +
                (i % 2 ? "stubborn quick_learner,timid 0 " : "skittish night_eyed,glutton 0 ") + name + "\n";
        if (i < 4) data += "a" + bb + name + "\n";
    }
    write(b.data, data + "s 1\n");
    set_level(b, 2, 30);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    at_stable(b);
    den(b, 970, 10, 0);
    b.seconds(32);
    Fake::Off o = *last_offer(b, 960);
    take_sent(b, 2);
    o.cb(kServer, 2, 960, o.user);
    auto check = [&](const std::string& what) {
        const auto sent = wins(sent_to(b, 2));
        CHECK_MESSAGE(sent.size() == 1u, what);
        if (!sent.empty()) CHECK_MESSAGE(kiln_has(sent.back(), "\"model\":"), what);
        relay_down(b, 2);
    };
    check("list");
    for (const char* key : {"tab.journal", "tab.guide", "beast.Bartholomew-the-1005", "pair"}) {
        b.look(std::string("ev click ") + key);
        relay_up(b, 2, 0xBB);
        check(key);
    }
}

TEST_CASE("first beast: one blow from full health to the minimum, seen before its HitEvent arrives: the player is still told") {
    BeastRig b(kFirst);
    first_wolf(b);
    b.seconds(2);
    b.r.fake.attrs[{50, EMF_ATTR_HEALTH}] = 5;  // the health is down; the event comes with the next step
    b.r.fake.tick += 1;
    b.host->tick(kServer);
    deliver(b.r.fake, "HitEvent", hit_event(1, 50));
    b.seconds(5);
    CHECK(noted(b, "The wolf is beaten"));
}

// --- pack tactics (1.35.0): what beasts out together do for each other --------------------------------------------------
namespace {
// Beasts of these kinds (B1, B2 ...), all out beside player 1 as entities 1234, 1235 ...; foe 70 with 1000 health.
struct TeamRig : BeastRig {
    explicit TeamRig(const std::vector<std::string>& kinds, const char* abilities = "0", const char* tactics = "1", int points = 0,
                     const std::string& more = "", const char* armour = "0")
        : BeastRig({{"tactics", tactics}, {"abilities", abilities}, {"armour", armour}, {"call_cooldown_s", "0"},
                    {"call_mana_pct", "0"}, {"threat", "0"}, {"idle", "0"}}) {
        set_level(*this, 1, 30);
        std::string data;
        for (size_t i = 0; i < kinds.size(); ++i) {
            const std::string name = "B" + std::to_string(i + 1);
            data += "b 0x00000000000000aa " + kinds[i] + " 0 0 " + name + "\ny 0x00000000000000aa " + std::to_string(points) + " " + name + "\n";
        }
        write(this->data, data + more);
        r.fake.session = 2;
        fire_load(1);
        seconds(1);
        for (size_t i = 0; i < kinds.size(); ++i) {
            next_beast(*this, 1234 + static_cast<uint32_t>(i));
            const std::string said = reply("beastmaster.call B" + std::to_string(i + 1));
            REQUIRE_MESSAGE(said.find("comes") != std::string::npos, said);
            put(1234 + static_cast<uint32_t>(i), 1.0 + static_cast<double>(i));
        }
        creature(*this, 70, 0, 6, kSkeletonFoe);
        r.fake.attrs[{70, EMF_ATTR_HEALTH}] = r.fake.attrs[{70, EMF_ATTR_MAX_HEALTH}] = 1000;
        component<ecs::SelectedTargets>(r.fake, 70);
        seconds(1);
        r.fake.damages.clear();
        r.fake.attr_adds.clear();
    }
    void put(uint32_t e, double x) { place(r.fake, e, x, 10, 0); }
    // What a hit adds: the extra damage dealt for it (0: none). Its events come back.
    int bite(uint32_t from, int32_t damage = 100, uint32_t foe = 70) {
        r.fake.damages.clear();
        deliver(r.fake, "HitEvent", hit(from, foe, -damage));
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
        int sum = 0;
        const auto dealt = r.fake.damages;
        for (const auto& [a, b, amount] : dealt) {
            CHECK(a == from);
            CHECK(b == foe);
            sum += amount;
        }
        CHECK(dealt.size() <= 1u);
        for (const auto& [a, b, amount] : dealt) deliver(r.fake, "HitEvent", hit(a, b, -amount));
        CHECK(r.fake.damages.size() == dealt.size());  // the extra hit adds nothing itself
        return sum;
    }
    // Health a hit on `to` gave back.
    int back(uint32_t to, int32_t damage = 50) {
        r.fake.attrs[{to, EMF_ATTR_MAX_HEALTH}] = 200;
        r.fake.attrs[{to, EMF_ATTR_HEALTH}] = 100;
        r.fake.attr_adds.clear();
        deliver(r.fake, "HitEvent", hit(70, to, -damage));
        REQUIRE_MESSAGE(host->status(id) == "running", host->status(id));
        int sum = 0;
        for (const auto& [e, a, d] : r.fake.attr_adds)
            if (e == to && a == EMF_ATTR_HEALTH) sum += d;
        return sum;
    }
};
}  // namespace

TEST_CASE("tactics: Pack hunt: a foe a wolf bit takes 10 % more from a fox for 5 s, not from the wolf itself; a third adds nothing") {
    TeamRig b({"wolf", "fox", "hyena"});
    CHECK(b.bite(1234) == 0);
    CHECK(b.bite(1234) == 0);
    CHECK(b.bite(1235) == 10);
    CHECK(b.bite(1236) == 10);
    CHECK(b.bite(1234) == 10);
    b.seconds(6);
    CHECK(b.bite(1234) == 0);
}

TEST_CASE("tactics: one beast alone, another kin, one far from its owner, and the setting off: nothing") {
    TeamRig alone({"wolf"});
    alone.bite(1234);
    CHECK(alone.bite(1234) == 0);
    TeamRig mixed({"wolf", "sabretooth"});
    mixed.bite(1234);
    CHECK(mixed.bite(1235) == 0);
    TeamRig away({"wolf", "wolf"});
    away.bite(1234);
    away.put(1234, 40);
    CHECK(away.bite(1235) == 0);
    away.put(1234, 2);
    CHECK(away.bite(1235) == 10);
    TeamRig off({"wolf", "wolf", "boar"}, "0", "0");
    off.bite(1234);
    off.bite(1236);
    CHECK(off.bite(1235) == 0);
    CHECK_FALSE(says(off.reply("beastmaster.list"), "Pack hunt"));
    CHECK_FALSE(says(off.reply("beastmaster.talents B1"), "Pack hunt"));
    CHECK_FALSE(says(off.reply("beastmaster.guide"), "teams"));
    off.r.fake.settings["beastmaster.tactics"] = "1";  // live
    off.bite(1236);
    off.bite(1234);
    CHECK(off.bite(1235) == 15);
}

TEST_CASE("tactics: a rare coat has its animal's tactic, no more") {
    TeamRig b({"stormcrest", "white_wolf"});
    b.bite(1234);
    CHECK(b.bite(1235) == 10);
    CHECK(b.bite(1234) == 10);
}

TEST_CASE("tactics: another player's wolf is no company") {
    TeamRig b({"wolf"}, "0", "1", 0, "b 0x00000000000000bb wolf 0 0 Grey\n");
    next_beast(b, 1235);
    REQUIRE(says(b.reply("beastmaster.call Grey", 2, 0xBB), "comes"));
    b.put(1235, 2);
    b.put(2, 3);
    b.seconds(1);
    b.bite(1235);
    CHECK(b.bite(1234) == 0);
}

TEST_CASE("tactics: Side by side: a boar beside an aurochs takes 10 % less, not farther than 8 m; other beasts take all of it") {
    TeamRig b({"boar", "aurochs", "wolf"});
    CHECK(b.back(1234) == 5);
    CHECK(b.back(1235) == 5);
    CHECK(b.back(1236) == 0);
    b.put(1235, 15);
    CHECK(b.back(1234) == 0);
    b.put(1235, 2);
    b.r.fake.attr_adds.clear();
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // a blow that killed it gives nothing back
    deliver(b.r.fake, "HitEvent", hit(70, 1234, -50));
    CHECK_FALSE(b.added(1234, EMF_ATTR_HEALTH, 5));
}

TEST_CASE("tactics: Side by side and armour together never give back more than the hit") {
    TeamRig b({"boar", "boar"}, "0", "1", 0, "h 0x00000000000000aa 0 3 1.0000 B1\n", "1");
    CHECK(b.back(1235, 50) == 5);
    CHECK(b.back(1234, 50) == 50);
}

TEST_CASE("tactics: Pounce: a cat hits a foe that goes for another beast 15 % harder for 6 s from its first bite, once in a fight") {
    TeamRig b({"sabretooth", "lynx"});
    CHECK(b.bite(1234) == 0);  // it goes for nobody
    game_picks(b, 70, 1234);
    CHECK(b.bite(1234) == 0);  // for the cat itself
    CHECK(b.bite(1235) == 15);
    b.seconds(3);
    CHECK(b.bite(1235) == 15);
    b.seconds(4);
    CHECK(b.bite(1235) == 0);
    b.seconds(8);
    CHECK(b.bite(1235) == 0);  // still the same fight
    b.seconds(11);
    CHECK(b.bite(1235) == 15);
}

TEST_CASE("tactics: Shared rage: when a bear is hit the other hits 10 % harder for 5 s") {
    TeamRig b({"bear", "black_bear"});
    CHECK(b.bite(1234) == 0);
    b.back(1235);
    CHECK(b.bite(1235) == 0);
    CHECK(b.bite(1234) == 10);
    b.seconds(6);
    CHECK(b.bite(1234) == 0);
}

TEST_CASE("tactics: Slow poison: two snakes' poison lasts 2 s longer, with the same hits; one's does not") {
    for (const auto& [kinds, hits] : {std::pair{std::vector<std::string>{"snake", "rat"}, 8u}, std::pair{std::vector<std::string>{"snake", "wolf"}, 6u}}) {
        TeamRig b(kinds, "1", "1", 100);
        deliver(b.r.fake, "HitEvent", hit(1234, 70, -50));
        b.seconds(12);
        CHECK(b.r.fake.damages.size() == hits);
        for (const auto& d : b.r.fake.damages) CHECK(d == Dealt{1234, 70, 5});
    }
}

TEST_CASE("tactics: Hold and bite: a foe a tank bit takes 5 % more from the others; with Pounce or Pack hunt at most 15 %") {
    TeamRig b({"boar", "wolf", "wolf"});
    CHECK(b.bite(1235) == 0);
    CHECK(b.bite(1234) == 0);  // the tank itself gets none
    CHECK(b.bite(1235) == 5);
    CHECK(b.bite(1236) == 15);
    TeamRig cats({"boar", "lion", "lion"});
    game_picks(cats, 70, 1234);
    cats.bite(1234);
    CHECK(cats.bite(1235) == 15);
}

TEST_CASE("tactics: the extra comes in one hit with Sunder's") {
    TeamRig b({"bear", "wolf"}, "1", "1", 100);
    b.bite(1234);
    CHECK(b.bite(1235) == 25);
}

TEST_CASE("tactics: a foe's id given out again after its death is a new foe") {
    TeamRig b({"wolf", "wolf"});
    b.bite(1234);
    deliver(b.r.fake, "EntityDiedEvent", died_event(70));
    CHECK(b.bite(1235) == 0);
}

TEST_CASE("tactics: /beastmaster list and talents say who helps whom") {
    TeamRig b({"wolf", "fox", "boar"});
    const std::string s = b.reply("beastmaster.list");
    CAPTURE(s);
    CHECK(says(s, "Pack hunt: B1, B2"));
    CHECK(says(s, "Hold and bite: B1, B2, B3"));
    CHECK(says(b.reply("beastmaster.talents B1"), "Pack hunt: with B2"));
    b.put(1235, 60);
    CHECK_FALSE(says(b.reply("beastmaster.list"), "Pack hunt"));
    CHECK(says(b.reply("beastmaster.talents B1"), "Pack hunt: when out with B2"));
    CHECK(says(b.reply("beastmaster.talents B3"), "Side by side: needs another of its kind"));
    CHECK(says(b.reply("beastmaster.guide teams"), "takes 10 % more from the others for 5 s"));
}

TEST_CASE("tactics: the card says it, and Make active says with whom") {
    BeastRig b({{"tactics", "1"}});
    three_beasts(b);  // Fang a wolf, active; Tusk a boar and Rex a hound, stored
    at_stable(b);
    press(b, kE);
    click(b, "beast.Rex");
    click(b, "tab.beast");
    CHECK(shows(shown(b), "Pack hunt: when out with Fang"));
    click(b, "tab.stable");
    click(b, "make_active");
    CHECK(shows(shown(b), "Rex is active. Out together: Pack hunt with Fang."));
}

TEST_CASE("tactics: every line on the card holds at most 40 letters, with the longest names too") {
    BeastRig b({{"tactics", "1"}});
    const std::string a = " 0x00000000000000aa ";
    write(b.data, "b" + a + "boar 0 0 Bartholomew-the-1000\nb" + a + "boar 0 0 Bartholomew-the-1001\nb" + a +
                      "aurochs 0 0 Bartholomew-the-1002\nb" + a + "wolf 0 0 Bartholomew-the-1003\na" + a +
                      "Bartholomew-the-1001\na" + a + "Bartholomew-the-1002\na" + a + "Bartholomew-the-1003\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    std::istringstream in(b.reply("beastmaster.talents 1"));
    int n = 0;
    for (std::string l; std::getline(in, l);) {
        if (!says(l, "Side by side:") && !says(l, "Hold and bite:")) continue;
        CAPTURE(l);
        CHECK(l.size() <= 40);
        CHECK(says(l, "Barth"));
        ++n;
    }
    CHECK(n == 2);
}

// ---- the Orders page (orders.lua): the wheel's entries as a list, for a controller ----
namespace {
// The key of the row that shows `text` (its start) in the page as last drawn.
std::string key_of(const Fake::Win& w, const std::string& text) {
    for (size_t i = 0; i < w.texts.size(); ++i)
        if (!w.keys[i].empty() && w.texts[i].rfind(text, 0) == 0) return w.keys[i];
    return "<none>";
}
void choose(BeastRig& b, const std::string& text) {
    const std::string key = key_of(shown(b), text);
    REQUIRE_MESSAGE(key != "<none>", text);
    click(b, key);
}
// The first row that can be chosen: where the focus starts.
std::string first_choice(const Fake::Win& w) {
    for (size_t i = 0; i < w.keys.size(); ++i)
        if (!w.keys[i].empty()) return w.texts[i];
    return "";
}
void open_page(BeastRig& b) {
    b.r.fake.window_updates.clear();
    const size_t before = b.r.fake.windows.size();
    press(b, VK_NEXT);
    if (b.r.fake.windows.size() == before) press(b, VK_NEXT);  // the first closed the one open before
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    REQUIRE(!b.r.fake.windows.empty());
}
}  // namespace

TEST_CASE("orders page: its key opens a window with every entry of the ring wheel, none more") {
    BeastRig b;
    ring_wheel(b);
    for (const char* s : {"wolf", "boar", "hound"}) b.reply(std::string("beastmaster.give ") + s);
    next_beast(b, 1234);
    REQUIRE(says(b.reply("beastmaster.call Wolf"), "comes"));
    b.seconds(1);
    press(b, VK_F3);
    std::set<std::string> wheel, page;
    std::istringstream tree(b.reply("beastmaster.tree"));
    for (std::string l; std::getline(tree, l, '|');) wheel.insert(l);
    open_page(b);
    const Fake::Win w = b.r.fake.windows.back();
    CHECK(w.id == "beastmaster.orders");
    CHECK(w.close_key == VK_NEXT);
    CHECK(w.kind == EMF_WORLD_SERVER);
    std::vector<std::string> folded;
    for (size_t i = 0; i < w.keys.size(); ++i) {
        const std::string& t = w.texts[i];
        if (w.keys[i].empty()) {
            if (wheel.count(t)) page.insert(t);  // a ring's name
        } else if (t.size() > 3 && t.substr(t.size() - 3) == "...") {
            page.insert(t.substr(0, t.size() - 3));
            folded.push_back(t);
        } else {
            page.insert(t);
        }
    }
    CHECK(folded.size() == 2u);  // Mode and Call
    for (const std::string& f : folded) {
        choose(b, f);
        const Fake::Win g = shown(b);
        for (size_t i = 0; i < g.keys.size(); ++i)
            if (!g.keys[i].empty() && g.texts[i] != "Back") page.insert(g.texts[i]);
        choose(b, "Back");
    }
    CHECK(page == wheel);
}

TEST_CASE("orders page: its key closes it again, whether the window or the mod hears the key first") {
    BeastRig b;
    wolf_out(b);
    open_page(b);
    REQUIRE(b.r.fake.windows.size() == 1u);
    b.seconds(1);
    press(b, VK_NEXT);  // the mod first, then the window
    click(b, "", EMF_UI_CLOSED);
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(b.r.fake.windows_closed.size() == 1u);
    b.seconds(1);
    press(b, VK_NEXT);
    REQUIRE(b.r.fake.windows.size() == 2u);
    b.seconds(1);
    click(b, "", EMF_UI_CLOSED);  // the window first
    press(b, VK_NEXT);
    CHECK(b.r.fake.windows.size() == 2u);
    b.seconds(1);
    press(b, VK_NEXT);
    CHECK(b.r.fake.windows.size() == 3u);
}

TEST_CASE("orders page net: a joined player's key closes it again, whether the window or the mod hears the key first") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    const auto open = [&] {
        press_client(b, VK_NEXT);
        relay_up(b, 2, 0xBB);
        relay_down(b, 2);
    };
    open();
    REQUIRE(b.r.fake.windows.size() == 1u);
    b.seconds(1);
    press_client(b, VK_NEXT);
    client_click(b, "", EMF_UI_CLOSED);
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    CHECK(b.r.fake.windows.size() == 1u);
    CHECK(b.r.fake.windows_closed.size() == 1u);
    b.seconds(2);
    open();
    REQUIRE(b.r.fake.windows.size() == 2u);
    b.seconds(1);
    client_click(b, "", EMF_UI_CLOSED);
    open();
    CHECK(b.r.fake.windows.size() == 2u);
    b.seconds(2);
    open();
    CHECK(b.r.fake.windows.size() == 3u);
}

TEST_CASE("orders page: a choice closes it and is for the creature looked at when it opened, wherever that and the camera went") {
    BeastRig b;
    wolf_out(b);
    armed(b, 1234);
    place(b.r.fake, 1234, -2, 10, 0);
    b.look(1, 0, 10.5, 0, 0);
    creature(b, 70, 0, 10, kWildBeast);
    creature(b, 71, 10, 0, kWildBeast);
    b.seconds(1);
    open_page(b);
    CHECK(first_choice(shown(b)) == "Attack");
    CHECK(shows(shown(b), "You look at a creature"));
    place(b.r.fake, 70, -9, 10, 9);
    b.look(1, 0, 10.5, 0, 90);  // now 71 is under the crosshair
    choose(b, "Attack");
    CHECK(b.r.fake.windows_closed == std::vector<std::string>{"beastmaster.orders"});
    b.seconds(1);
    CHECK(b.noted("Your beasts attack (1)."));
    CHECK(ordered(b, 1234) == 70u);
    const size_t n = b.r.fake.windows.size();
    open_page(b);  // and it opens again
    CHECK(b.r.fake.windows.size() == n + 1);
}

TEST_CASE("orders page: Go there sends them to the ground looked at when it opened") {
    BeastRig b;
    wolf_out(b);
    look_down(b, 5.71);  // the ground 20 m ahead
    open_page(b);
    look_down(b, -10);  // the sky
    choose(b, "Go there");
    REQUIRE(b.r.fake.ground_asks.size() == 1u);
    CHECK(b.r.fake.ground_asks[0].z == doctest::Approx(20).epsilon(0.01));
    ground(b, 11);
    REQUIRE(b.r.fake.ground_asks.size() == 2u);
    CHECK(b.r.fake.ground_asks[1].z == doctest::Approx(10).epsilon(0.01));
    ground(b, 11);
    CHECK(b.noted("Wolf goes there and guards the spot."));
}

TEST_CASE("orders page: the most useful entry comes first") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    open_page(b);
    CHECK(first_choice(shown(b)) == "Tame (weakened)");  // no beast, nothing in sight
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 90, 100);
    b.seconds(1);
    open_page(b);
    CHECK(first_choice(shown(b)) == "Feed (bait)");
    CHECK(shows(shown(b), "You look at a wolf (90 % health)."));
    b.r.fake.attrs[{50, EMF_ATTR_HEALTH}] = 20;
    open_page(b);
    CHECK(first_choice(shown(b)) == "Tame (weakened)");
    place(b.r.fake, 50, 0, 10, 6);
    choose(b, "Tame");
    b.seconds(5);
    CHECK(b.noted("You tamed a wolf"));
    BeastRig c;
    c.reply("beastmaster.give wolf");
    c.look(1, 0, 10.5, 0, 0);
    open_page(c);
    CHECK(first_choice(shown(c)) == "Call Wolf");
    wolf_out(c);
    place(c.r.fake, 1234, 0, 10, 5);
    open_page(c);
    CHECK(first_choice(shown(c)) == "Stay");  // looking at it
    CHECK(shows(shown(c), "You look at Wolf"));
}

TEST_CASE("orders page: Inspect and the modes answer in it and leave it open; a row from before does nothing") {
    BeastRig b;
    wolf_out(b);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 90, 100);
    b.seconds(1);
    open_page(b);
    choose(b, "Inspect");
    CHECK(b.r.fake.windows_closed.empty());
    CHECK(shows(shown(b), "Wolf: can be tamed."));
    choose(b, "Mode (defending)");
    const std::string passive = key_of(shown(b), "Passive");
    choose(b, "Passive");
    CHECK(b.r.fake.windows_closed.empty());
    CHECK(shows(shown(b), "Your beasts are passive"));
    CHECK(key_of(shown(b), "Mode (passive)") != "<none>");
    choose(b, "Mode (passive)");
    choose(b, "Assist");
    click(b, passive);  // drawn before the page changed
    click(b, "o.99.9,9");
    click(b, "tab.stable");
    CHECK(says(b.reply("beastmaster.mode"), "assist"));
    click(b, "", EMF_UI_CLOSED);
    click(b, key_of(shown(b), "Attack"));  // closed: nothing
    b.seconds(1);
    CHECK_FALSE(b.noted("Your beasts attack"));
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("orders page: in the game's look it is the list, with what is looked at beside it and the focus on the first") {
    LookRig b;
    b.reply("beastmaster.give wolf");
    b.BeastRig::look(1, 0, 10.5, 0, 0);
    press(b, VK_NEXT);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(b.r.fake.windows.empty());
    std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "n 1|orders|game|server|nil|rows o.1."));
    CHECK(kiln_has(s, "=Call Wolf*,o.1."));
    CHECK(kiln_has(s, "|detail H=Orders,-=You look at no creature.|actions "));
    b.look("hide");
    press(b, VK_NEXT);  // it closes
    press(b, VK_NEXT);
    REQUIRE(b.r.fake.windows.size() == 1u);  // the drawing is off: the plain window
    CHECK(b.r.fake.windows.back().id == "beastmaster.orders");
}

TEST_CASE("orders page net: a joined player's key opens it on their game for what they look at; a choice acts on the server and closes it") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    b.spawnable(1);
    press_client(b, VK_NEXT);
    press_client(b, VK_NEXT);  // the answer is on its way: asked once
    REQUIRE(sent_up(b).size() == 1u);
    CHECK(says(sent_up(b)[0], "\"t\":\"orders\""));
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE(b.r.fake.windows.size() == 1u);
    const Fake::Win w = b.r.fake.windows.back();
    CHECK(w.kind == EMF_WORLD_CLIENT);
    CHECK(w.close_key == VK_NEXT);
    CHECK(first_choice(w) == "Call Grey (wolf)");
    CHECK(key_of(w, "Call Fang") == "<none>");  // the host's
    const std::string grey = key_of(w, "Call Grey");
    // another player, another page, not a key of it: nothing
    from_player(b, 1, 0xAA, "{\"t\":\"click\",\"n\":1,\"key\":\"" + grey + "\"}");
    from_player(b, 2, 0xBB, "{\"t\":\"click\",\"n\":7,\"key\":\"" + grey + "\"}");
    for (const char* key : {"o.1.9,9", "o.1.", "o.1.,", "g.1.99", "g.1.1", "g..", "back.7", "o.1.1", "active.1"})
        from_player(b, 2, 0xBB, std::string("{\"t\":\"click\",\"n\":1,\"key\":\"") + key + "\"}");
    CHECK(b.r.fake.spawns.empty());
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    take_sent(b, 2);
    client_click(b, grey);
    relay_up(b, 2, 0xBB);
    CHECK(b.r.fake.spawns.size() == 1u);
    CHECK(has_part(sent_to(b, 2), "\"t\":\"close\"", "\"n\":1"));
    CHECK(has_part(sent_to(b, 2), "\"t\":\"note\"", "Grey the wolf comes"));
    relay_down(b, 2);
    CHECK(b.r.fake.windows_closed == std::vector<std::string>{"beastmaster.stable"});
    from_player(b, 2, 0xBB, "{\"t\":\"click\",\"n\":1,\"key\":\"" + grey + "\"}");  // used up
    CHECK(b.r.fake.spawns.size() == 1u);
}

TEST_CASE("orders page net: a joined player whose game draws the game's look gets the list") {
    LookRig b(true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    press_client(b, VK_NEXT);
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(b.r.fake.windows.empty());
    const std::string s = b.look();
    CAPTURE(s);
    CHECK(kiln_has(s, "|game|client|nil|rows o.1."));
    CHECK(kiln_has(s, "=Call Grey (wolf)*,"));
}

TEST_CASE("orders page net: a server that does not know it, or without Beastmaster, is told to the player") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    press_client(b, VK_NEXT);
    client_steps(b, 4 * 60);
    CHECK(b.noted("has no Orders page"));
    CHECK(sent_up(b).size() >= 1u);
    BeastRig c({}, true);
    c.r.fake.net_peer_version = 0;
    press_client(c, VK_NEXT);
    CHECK(c.noted("No Beastmaster answers on this server"));
    CHECK(sent_up(c).empty());
}

TEST_CASE("orders page net: /beastmaster orders opens it too; a game that does not know the page is told; no server can open it on and on") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    CHECK(says(b.reply("beastmaster.orders", 2, 0xBB), "needs Beastmaster 1.35"));
    CHECK(sent_to(b, 2).empty());
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"orders":true})");
    for (int i = 1; i <= 3; ++i) {
        b.reply("beastmaster.orders", 2, 0xBB);
        relay_down(b, 2);
        REQUIRE(b.r.fake.windows.size() == static_cast<size_t>(i));
        client_click(b, "", EMF_UI_CLOSED);
        relay_up(b, 2, 0xBB);
        b.r.fake.tick += 4 * 60;
    }
    b.reply("beastmaster.orders", 2, 0xBB);  // three closed without a choice
    relay_down(b, 2);
    CHECK(b.r.fake.windows.size() == 3u);
    CHECK(has_part(sent_up(b), "\"t\":\"closed\""));
    relay_up(b, 2, 0xBB);
    b.r.fake.tick += 60 * 60;
    b.reply("beastmaster.orders", 2, 0xBB);
    relay_down(b, 2);
    CHECK(b.r.fake.windows.size() == 4u);
    client_click(b, key_of(b.r.fake.windows.back(), "Attack"));  // a choice
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    b.reply("beastmaster.orders", 2, 0xBB);  // at once after a choice
    relay_down(b, 2);
    CHECK(b.r.fake.windows.size() == 5u);
    client_click(b, "", EMF_UI_CLOSED);
    relay_up(b, 2, 0xBB);
    b.reply("beastmaster.orders", 2, 0xBB);  // at once after a close: no
    relay_down(b, 2);
    CHECK(b.r.fake.windows.size() == 5u);
    b.r.fake.tick += 30;
    press_client(b, VK_NEXT);  // the key always
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    CHECK(b.r.fake.windows.size() == 6u);
}

TEST_CASE("orders page: the host's chat word opens it on their own game") {
    BeastRig b;
    b.reply("beastmaster.orders");
    REQUIRE(b.r.fake.windows.size() == 1u);
    CHECK(b.r.fake.windows.back().id == "beastmaster.orders");
}

TEST_CASE("orders page: a new creature on the id of the one looked at is not what a choice is for") {
    BeastRig b;
    wolf_out(b);
    place(b.r.fake, 1234, -2, 10, 0);
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 90, 100);
    component<ecs::SpawnTime>(b.r.fake, 50).spawnTime.value = kSpawnNs;
    b.seconds(1);
    open_page(b);
    choose(b, "Inspect");
    CHECK(shows(shown(b), "Wolf: can be tamed."));
    component<ecs::SpawnTime>(b.r.fake, 50).spawnTime.value = kSpawnNs + 5000000000LL;  // another creature now, behind them
    place(b.r.fake, 50, 0, 10, -9);
    choose(b, "Inspect");
    CHECK(shows(shown(b), "Look at a creature (within 40 m) to inspect it."));
    choose(b, "Attack");
    b.seconds(1);
    CHECK(b.noted("No monster where you look"));
}

TEST_CASE("orders page: one left open when another world loads does nothing there, and opens again") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    open_page(b);
    const std::string call = key_of(shown(b), "Call Wolf");
    REQUIRE(call != "<none>");
    b.r.fake.session = 2;
    fire_load(1);  // the same world again: the same player, the same beast
    b.seconds(1);
    CHECK(b.r.fake.windows_closed == std::vector<std::string>{"beastmaster.orders"});
    b.spawnable(1);
    click(b, call);
    b.seconds(1);
    CHECK(b.r.fake.spawns.empty());
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    open_page(b);
    choose(b, "Call Wolf");
    CHECK(b.r.fake.spawns.size() == 1u);
}

TEST_CASE("orders page net: after a choice a controller's button opens the next one at once, after a close not") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"orders":true})");
    auto button = [&] {
        b.reply("beastmaster.orders", 2, 0xBB);
        relay_down(b, 2);
        relay_up(b, 2, 0xBB);
        return b.r.fake.windows.size();
    };
    REQUIRE(button() == 1u);
    for (size_t n = 2; n <= 6; ++n) {  // one order after the other
        client_click(b, key_of(b.r.fake.windows.back(), "Tame"));
        relay_up(b, 2, 0xBB);
        relay_down(b, 2);
        CHECK(button() == n);
    }
    client_click(b, "", EMF_UI_CLOSED);
    relay_up(b, 2, 0xBB);
    CHECK(button() == 6u);
    b.r.fake.tick += 4 * 60;
    CHECK(button() == 7u);
    client_click(b, key_of(b.r.fake.windows.back(), "Inspect"));  // it stays; closed after that is a close
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    client_click(b, "", EMF_UI_CLOSED);
    relay_up(b, 2, 0xBB);
    CHECK(button() == 7u);
}

TEST_CASE("orders page net: a server whose world still loads says so, not that it is too old") {
    BeastRig b({}, true, false);
    b.r.fake.net_peer_version = 1;
    press_client(b, VK_NEXT);
    relay_up(b, 2, 0xBB);  // no world data yet
    relay_down(b, 2);
    client_steps(b, 4 * 60);
    CHECK(b.noted("The Orders page did not open: try again in a moment."));
    CHECK_FALSE(b.noted("has no Orders page"));
    from_server(b, R"({"t":"orders"})");  // not asked for: no note
    client_steps(b, 60);
    CHECK(b.r.fake.windows.empty());
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("orders page: the chat word says so when it cannot open") {
    BeastRig b;
    b.r.fake.window_open_ok = false;  // another window is open
    CHECK(says(b.reply("beastmaster.orders"), "did not open"));
    b.r.fake.window_open_ok = true;
    CHECK_FALSE(says(b.reply("beastmaster.orders"), "did not open"));
}

TEST_CASE("orders page: after an answer in it the list keeps its order") {
    BeastRig b;
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    b.reply("beastmaster.give wolf");
    b.seconds(1);
    open_page(b);
    const auto before = shown(b).texts;
    CHECK(first_choice(shown(b)) == "Tame (weakened)");
    choose(b, "Inspect");
    const auto after = shown(b).texts;
    CHECK(first_choice(shown(b)) == "Tame (weakened)");
    REQUIRE(after.size() == before.size());
    for (size_t i = 1; i < after.size(); ++i) CHECK(after[i] == before[i]);
}

TEST_CASE("tactics: the guide says who gets Hold and bite and the most they add") {
    TeamRig b({"boar", "aurochs"});
    b.bite(1234);
    CHECK(b.bite(1235) == 0);  // another tank gets nothing from it
    const std::string s = b.reply("beastmaster.guide teams");
    CHECK(says(s, "takes 5 % more from your beasts that are none of these for 5 s"));
    CHECK(says(s, "Together they add at most 15 % to a bite."));
}

TEST_CASE("tactics: a player and another player's beast are no foes, and Ambush's blow sets off one extra hit, no chain") {
    TeamRig b({"wolf", "wolf"}, "0", "1", 100, "", "0");
    b.r.fake.damages.clear();
    for (uint32_t to : {1u, 2u, 1235u}) deliver(b.r.fake, "HitEvent", hit(1234, to, -100));
    creature(b, 71, 0, 5, 11);  // on the players' side, as another player's beast
    for (uint32_t from : {1234u, 1235u, 1234u}) deliver(b.r.fake, "HitEvent", hit(from, 71, -100));
    CHECK(b.r.fake.damages.empty());
    size_t seen = 0;
    for (uint32_t from : {1234u, 1235u, 1234u, 1235u}) deliver(b.r.fake, "HitEvent", hit(from, 70, -100));
    for (int round = 0; round < 20 && seen < b.r.fake.damages.size(); ++round) {  // each blow dealt comes back as a hit
        const auto dealt = b.r.fake.damages;
        for (; seen < dealt.size(); ++seen) {
            const auto& [from, to, amount] = dealt[seen];
            deliver(b.r.fake, "HitEvent", hit(from, to, -amount));
        }
    }
    CHECK(seen == b.r.fake.damages.size());
    CHECK(seen <= 8u);
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("speed: what a bite costs with four players and sixteen beasts out") {
    BusyWorld b(3500, 30, 10);
    b.play(1200);
    const uint32_t beast = b.fighter(0);
    REQUIRE(beast != 0);
    StepCount count(*b.host, b.id);
    for (int i = 0; i < 50; ++i) {
        count.skip();
        deliver(b.r.fake, "HitEvent", hit_event(beast, BusyWorld::kHitters));
        deliver(b.r.fake, "HitEvent", hit_event(BusyWorld::kHitters, beast));
        count.end_step();
    }
    INFO(count.text("a bite and a hit back"));
    if (std::getenv("BM_STEP_COST")) std::printf("%s", count.text("a bite and a hit back").c_str());
    CHECK(count.worst.calls < 75);
    CHECK(count.worst.lua < 2500);
}

TEST_CASE("tactics: a passive boar beside another boar has both helps, and never more health back than the hit took") {
    TeamRig b({"boar", "boar"});
    CHECK(b.back(1234, 50) == 5);
    b.reply("beastmaster.mode passive");
    CHECK(b.back(1234, 50) == 27);  // 5 of 50, then half of the 45 left
    for (int hit : {1, 2, 5, 9, 50, 99}) CHECK(b.back(1234, hit) < hit);
    TeamRig a({"boar", "boar"}, "0", "1", 0, "h 0x00000000000000aa 0 3 1.0000 B1\n", "1");  // the first in its armour
    a.reply("beastmaster.mode passive");
    CHECK(a.back(1235, 50) == 27);
    for (int hit : {1, 2, 5, 9, 50, 99}) CHECK(a.back(1234, hit) <= hit);
    a.r.fake.attr_adds.clear();
    a.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;  // a killing blow
    deliver(a.r.fake, "HitEvent", hit(70, 1234, -50));
    CHECK_FALSE(a.added(1234, EMF_ATTR_HEALTH, 5));
    CHECK_FALSE(a.added(1234, EMF_ATTR_HEALTH, 25));
}

// ---- trials (trials.lua): waves of wild animals for the beasts out, at a Training Grounds ----
namespace {
// Player 1 (level 10) at (0, 10, 0) with Fang the wolf (1234) and Tusk the boar (1235) out, a Training Grounds at
// (10, 10, 0) in the base of the flame altar at (0, 0).
struct TrialRig : BeastRig {
    size_t set_up = 0;  // the spawns whose components are set
    explicit TrialRig(const std::string& more = "") {
        spawnable(3);
        write(data, "b " + kMine + " wolf 0 1 Fang\nb " + kMine + " boar 0 1 Tusk\na " + kMine + " Fang\na " + kMine +
                        " Tusk\ns 1\n" + more);
        r.fake.session = 2;
        fire_load(1);
        training_grounds(*this, 960, 10, 0);
        for (uint32_t p : {1u, 2u}) r.fake.attrs[{p, EMF_ATTR_HEALTH}] = r.fake.attrs[{p, EMF_ATTR_MAX_HEALTH}] = 100;
        play(33);
    }
    void play(int n) {
        for (int i = 0; i < n; ++i) {
            seconds(1);
            send_events();  // the game takes them
            for (; set_up < r.fake.spawns.size(); ++set_up)
                for (const auto& [hash, bytes] : r.fake.spawns[set_up].extra)
                    r.fake.components[{hash, 1234 + static_cast<uint32_t>(set_up)}] = bytes;
        }
    }
    // The game's answers to every ground asked for: `y`; the first `bad` of them 9 m higher (a roof).
    void grounds_at(double y, size_t bad = 0) {
        const auto asks = r.fake.ground_asks;
        r.fake.ground_asks.clear();
        for (size_t i = 0; i < asks.size(); ++i) {
            EmfGround g{};
            g.size = sizeof g;
            g.status = EMF_GROUND_OK;
            g.x = asks[i].x;
            g.y = i < bad ? y + 9 : y;
            g.z = asks[i].z;
            g.why = "";
            asks[i].cb(asks[i].world, &g, asks[i].user);
        }
    }
    // A trial begun; its first wave is out.
    void begin(const std::string& level = "1") {
        const std::string said = reply("beastmaster.trial " + level);
        REQUIRE_MESSAGE(says(said, "trial for Fang and Tusk"), said);
        spawnable(20);
        for (uint32_t id = r.fake.next_spawn_id; id < r.fake.next_spawn_id + 20; ++id) {
            component<ecs::Health>(r.fake, id).dataStorage[2] = 100;
            component<ecs::SpawnTime>(r.fake, id).spawnTime.value = 7000000000000LL + id;
        }
        grounds_at(10);
        play(7);
    }
    // The trial's foes in the world.
    std::vector<uint32_t> foes() {
        std::vector<uint32_t> out;
        for (uint32_t id = 1236; id < r.fake.next_spawn_id; ++id)
            if (!destroyed(*this, id) && r.fake.components.count({ecs::ScaleComponent::kHash, id})) out.push_back(id);
        return out;
    }
    // Fang bites each foe to its minimum health.
    void beat() {
        for (uint32_t id : foes()) {
            deliver(r.fake, "HitEvent", hit_event(1234, id));
            r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 1;
        }
        play(1);
    }
    void win() {
        for (int i = 0; i < 4 && !foes().empty(); ++i) {
            beat();
            play(12);
        }
    }
};
}  // namespace

TEST_CASE("trial: a wave of wolves is told as wolves") {
    TrialRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n", "require(\"trials\").KINDS = {}\nlocal wild_mod = require(\"wild\")\n");
    b.play(33);
    b.spawnable(1);
    CHECK(says(b.reply("beastmaster.call Tusk"), "comes"));  // the reload left it at home
    b.play(5);
    b.begin();
    CHECK(b.noted("Wave 1 of 2: 2 wolves. 3:00 left."));
}

TEST_CASE("trial: two waves of wild animals at the player's level come from open ground; beaten, they are gone and the beasts that bit earn points") {
    TrialRig b;
    CHECK(says(b.reply("beastmaster.trial"), "1. Novice: 2 waves, 3 min. Open.\n2. Veteran: 3 waves, 4 min. Win Novice first."));
    CHECK(b.reply("beastmaster.trial 2") == "Win the Novice trial first.");
    b.begin("nov");
    CHECK(b.noted("Novice trial: 2 waves in 3 min. The first comes in 5 s. You may help your beasts."));
    REQUIRE(b.foes().size() == 2);
    b.play(1);
    for (uint32_t id : b.foes()) {
        const auto& s = b.r.fake.spawns[id - 1234];
        CHECK(std::hypot(s.x - 10, s.z) == doctest::Approx(14));
        CHECK(now_of<ecs::Level>(b, id).dataStorage[0] == 10);
        CHECK(now_of<ecs::Health>(b, id).dataStorage[1] == 1);  // it cannot fall under 1 health
        REQUIRE_FALSE(orders_of(b, id).empty());                // it goes at a beast
        CHECK((orders_of(b, id)[0].target == 1234 || orders_of(b, id)[0].target == 1235));
    }
    CHECK(says(b.saved(), "\ntf 1236 " + std::to_string(7000000000000LL + 1236) + " "));
    CHECK(says(b.reply("beastmaster.trial 1"), "Your trial is under way"));
    b.beat();
    CHECK(destroyed(b, 1236));
    CHECK(destroyed(b, 1237));
    CHECK(b.noted("Wave 1 is beaten. The next comes in 10 s."));
    b.play(11);
    REQUIRE(b.foes().size() == 3);  // one and a half for each beast
    b.beat();
    b.play(1);
    CHECK(b.foes().empty());
    CHECK(b.noted("Novice trial won in 0:"));
    CHECK(b.noted("Fang: 3 loyalty points. The Veteran trial is open now."));  // Tusk bit nothing
    const std::string saved = b.saved();
    CAPTURE(saved);
    CHECK(says(saved, "y " + kMine + " 3 Fang"));  // the points of the trial and none for its foes
    CHECK_FALSE(says(saved, "y " + kMine + " 1 Tusk"));
    CHECK(says(saved, "\ntr " + kMine + " "));
    CHECK(says(saved, "\ntb " + kMine + " 24.00 Fang"));
    CHECK_FALSE(says(saved, "\ntf "));
    CHECK(b.r.fake.damages.empty());  // no killing blow in its owner's name: no loot, no XP
}

TEST_CASE("trial: a beast has one reward in 24 game hours, also over a save; the best time is kept and the next trial opens") {
    TrialRig b("tr " + kMine + " 9 - -\ntb " + kMine + " 5.00 Fang\n");
    set_daytime(b.r.fake, 8.0);
    b.play(2);
    CHECK(says(b.reply("beastmaster.trial"), "Won, your best time is 0:09."));
    CHECK(says(b.reply("beastmaster.trial"), "game hours): Fang in 5 h."));
    b.begin("1");
    b.win();
    CHECK(b.noted("(your best: 0:09). Fang had a reward today."));
    CHECK_FALSE(says(b.saved(), "y " + kMine));
    set_daytime(b.r.fake, 14.0);
    b.play(2);
    CHECK_FALSE(says(b.reply("beastmaster.trial"), "Fang in"));
    CHECK_FALSE(says(b.saved(), "\ntb "));
    b.begin("2");
    REQUIRE(b.foes().size() == 2);
    CHECK(now_of<ecs::Health>(b, b.foes()[0]).dataStorage[3] == 0);  // as healthy as a wild one
    b.win();
    CHECK(b.noted("Fang: 6 loyalty points. The Champion trial is open now."));
}

TEST_CASE("trial: the Champion trial ends with a leader; all three won are a milestone") {
    TrialRig b("tr " + kMine + " 60 70 -\n");
    b.begin("champion");
    REQUIRE(b.foes().size() == 2);
    b.beat();
    b.play(11);
    REQUIRE(b.foes().size() == 3);
    b.beat();
    b.play(11);
    REQUIRE(b.foes().size() == 2);
    const uint32_t boss = b.foes().back();
    CHECK(now_of<ecs::ScaleComponent>(b, boss).uniformScale == doctest::Approx(1.3 * 1.25 * 1.013));  // an aurochs
    CHECK(now_of<ecs::Health>(b, boss).dataStorage[3] == 70);  // 1.7 times its base of 100
    b.win();
    CHECK(b.noted("Fang: 9 loyalty points."));
    b.play(10);
    CHECK(b.noted("Milestone reached: Trial Champion."));
}

TEST_CASE("trial: refused away from a Training Grounds, without a beast out, under roofs, with the setting off; one at a time there") {
    TrialRig b;
    place(b.r.fake, 1, -12, 10, 0);
    CHECK(says(b.reply("beastmaster.trial 1"), "go within 20 m of one"));
    place(b.r.fake, 1, 0, 10, 0);
    CHECK(says(b.reply("beastmaster.trial 1", 2, 0xBB), "Call your beasts first"));
    CHECK(says(b.reply("beastmaster.trial 7"), "Trials are 1 to 3"));
    REQUIRE(says(b.reply("beastmaster.trial 1"), "a look at the ground"));
    CHECK(says(b.reply("beastmaster.trial 1", 2, 0xBB), "Another player's trial"));
    CHECK(b.r.fake.ground_asks.size() == 12);
    b.grounds_at(10, 11);  // one open spot
    b.play(2);
    CHECK(b.noted("No trial here: the animals need open, level ground"));
    CHECK(b.foes().empty());
    REQUIRE(says(b.reply("beastmaster.trial 1"), "a look at the ground"));  // it may be tried again
    b.play(16);  // the game never answers
    CHECK(b.reply("beastmaster.trial stop") == "No trial of yours is under way.");
    b.grounds_at(10);  // too late: nothing
    b.play(8);
    CHECK(b.foes().empty());
    b.r.fake.settings["beastmaster.trials"] = "0";
    CHECK(b.reply("beastmaster.trial 1") == "Trials are off on this world.");
}

TEST_CASE("trial: however it ends, its foes leave the world and nothing is won") {
    const std::pair<const char*, std::function<void(TrialRig&)>> ends[] = {
        {"Trial lost: none of its beasts is left", [](TrialRig& b) {
             for (uint32_t id : {1234u, 1235u}) {
                 b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 0;
                 deliver(b.r.fake, "EntityDiedEvent", died_event(id));
             }
         }},
        {"Trial lost: none of its beasts is left", [](TrialRig& b) { b.reply("beastmaster.dismiss all"); }},
        {"Trial lost: you fell", [](TrialRig& b) { b.r.fake.attrs[{1, EMF_ATTR_HEALTH}] = 0; }},
        {"Trial lost: you left it", [](TrialRig& b) { place(b.r.fake, 1, 60, 10, 0); b.play(9); }},
        {"Trial lost: the time is up", [](TrialRig& b) { b.play(180); }},
        {"trials were turned off", [](TrialRig& b) { b.r.fake.settings["beastmaster.trials"] = "0"; }},
        {"", [](TrialRig& b) { CHECK(b.reply("beastmaster.trial stop") == "You ended the trial."); }},
        {"", [](TrialRig& b) { b.r.fake.components.erase({ecs::PlayerState::kHash, 1}); }},
    };
    for (const auto& [text, end] : ends) {
        TrialRig b;
        b.begin();
        const auto foes = b.foes();
        REQUIRE(foes.size() == 2);
        end(b);
        b.play(3);
        CAPTURE(std::string(text));
        CHECK(b.host->status(b.id) == "running");
        for (uint32_t id : foes) CHECK(std::count(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), id) == 1);
        if (*text) CHECK(b.noted(text));
        CHECK_FALSE(says(b.saved(), "\ntf "));
        CHECK_FALSE(says(b.saved(), "\ntr "));
        const size_t spawned = b.r.fake.spawns.size();
        b.play(15);
        CHECK(b.r.fake.spawns.size() <= spawned + 2);  // no wave more (a fallen beast may come back)
    }
}

TEST_CASE("trial: a beast that fell is out of it, also when the settings let it come back at once") {
    TrialRig b;
    b.r.fake.settings["beastmaster.rest_s"] = "0";
    b.begin();
    for (uint32_t id : {1234u, 1235u}) {
        b.r.fake.attrs[{id, EMF_ATTR_HEALTH}] = 0;
        deliver(b.r.fake, "EntityDiedEvent", died_event(id));
    }
    b.play(3);
    CHECK(b.noted("Trial lost: none of its beasts is left"));
    CHECK_FALSE(says(b.saved(), "\ntf "));
}

TEST_CASE("trial: a beast told to Stay is not in it; with no other it says to tell them to follow") {
    TrialRig b;
    b.reply("beastmaster.stay Tusk");
    b.play(2);
    CHECK(says(b.reply("beastmaster.trial 1"), "trial for Fang:"));
    b.reply("beastmaster.trial stop");
    b.reply("beastmaster.stay Fang");
    b.play(2);
    CHECK(b.reply("beastmaster.trial 1") == "Your beasts here are told to stay: tell them to follow you first.");
}

TEST_CASE("go: a loader that cannot look at the ground says so") {
    TrialRig b;
    b.edit_main("local function now(world)\n\treturn saving.now or world:tick() / 60\nend\n",
                "emf.command(\"test_old\", \"\", function() rawset(emf, \"ground_at\", nil) end)\n");
    b.play(10);
    b.reply("beastmaster.test_old");
    CHECK(b.reply("beastmaster.go") == "Go there needs a newer mod loader.");
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("trial: when its Training Grounds is taken down it ends") {
    TrialRig b;
    b.play(20);
    b.begin();
    b.r.fake.components.erase({ecs::CurrentTransform::kHash, 960});
    b.r.fake.entities.erase(std::find(b.r.fake.entities.begin(), b.r.fake.entities.end(), 960u));
    b.play(100);
    CHECK(b.noted("its Training Grounds is gone"));
    CHECK(b.foes().empty());
}

TEST_CASE("trial: foes a reload of the script left in the world are taken out; another creature on the id stays") {
    TrialRig b;
    b.begin();
    const std::string saved = b.saved();
    REQUIRE(says(saved, "\ntf 1236 "));
    REQUIRE(says(saved, "\ntf 1237 "));
    component<ecs::SpawnTime>(b.r.fake, 1237).spawnTime.value = 5;  // the game gave the id out again
    b.r.fake.destroyed.clear();
    b.r.fake.session = 3;
    write(b.data, saved);
    fire_load(1);
    b.seconds(2);
    CHECK(destroyed(b, 1236));
    CHECK_FALSE(destroyed(b, 1237));
    CHECK_FALSE(says(b.saved(), "\ntf "));
    CHECK(b.reply("beastmaster.trial stop") == "No trial of yours is under way.");
}

TEST_CASE("trial: a foe cannot be tamed; one that runs off is put back, one nobody can reach comes to the platform") {
    TrialRig b;
    b.begin();
    const auto foes = b.foes();
    b.r.fake.attrs[{foes[0], EMF_ATTR_HEALTH}] = 10;
    place(b.r.fake, foes[0], 0, 10, 4);
    CHECK(says(b.reply("beastmaster.tame"), "There is no beast to tame near you"));
    place(b.r.fake, foes[0], 10, 10, 40);
    b.play(1);
    CHECK(teleports_of(b.r.fake, foes[0]) == 1);
    place(b.r.fake, foes[0], 10, 10, 10);
    b.play(27);
    REQUIRE(teleports_of(b.r.fake, foes[1]) >= 1);
    const auto& t = b.r.fake.teleports.back();
    CHECK(std::hypot(t.x - 10, t.z) == doctest::Approx(4.5));
}

TEST_CASE("trial: an animal goes at a beast 2 s after it came, again every 3 s until the first hit, then after 10 s without one") {
    TrialRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n", "do local real, n = emf.enemy_order, 0\n"
        "emf.enemy_order = function(...) n = n + 1; if n == 1 then return nil, \"not now\" end return real(...) end end\n"
        "local wild_mod = require(\"wild\")\n");
    b.play(33);
    b.reply("beastmaster.stay Tusk");
    b.spawnable(1);
    b.reply("beastmaster.call Tusk");
    b.play(3);
    b.begin();
    const uint32_t foe = b.foes().at(0);
    b.play(2);
    const size_t first = orders_of(b, foe).size();
    CHECK(first == 1);  // the game refused the one before: asked again the next second
    b.play(3);
    CHECK(orders_of(b, foe).size() == first + 1);
    b.play(3);
    CHECK(orders_of(b, foe).size() == first + 2);
    deliver(b.r.fake, "HitEvent", hit_event(1234, foe));
    b.r.fake.attrs[{foe, EMF_ATTR_HEALTH}] = 50;
    b.play(8);
    CHECK(orders_of(b, foe).size() == first + 2);  // it fights
    b.play(4);
    CHECK(orders_of(b, foe).size() == first + 3);
}

TEST_CASE("trial: the animals come on the side of the beasts, not on top of them") {
    TrialRig b;
    for (uint32_t id : {1234u, 1235u}) place(b.r.fake, id, 10, 10, -14);  // at one of the places, or between two
    b.begin();
    REQUIRE(b.foes().size() == 2);
    // The places are 30 degrees apart on a circle of 14 m; one nearer than 33.2 degrees (8 m) to the beasts is no good. So the
    // nearest good one is less than 63.2 degrees from them (14.7 m) and the next less than 93.2 (20.4 m), however the circle
    // is turned.
    std::vector<double> d;
    for (uint32_t id : b.foes()) {
        const auto& s = b.r.fake.spawns[id - 1234];
        d.push_back(std::hypot(s.x - 10, s.z + 14));
    }
    std::sort(d.begin(), d.end());
    CHECK(d[0] >= 8);
    CHECK(d[0] < 14.7);
    CHECK(d[1] < 20.4);
}

TEST_CASE("trial: with the beasts out but far off it says so") {
    TrialRig b;
    for (uint32_t id : {1234u, 1235u}) place(b.r.fake, id, 10, 10, 55);
    CHECK(b.reply("beastmaster.trial 1") == "Your beasts are not here yet: wait until they are at the Training Grounds.");
}

TEST_CASE("trial: the beasts in training there are inside while it runs") {
    TrialRig b("b " + kMine + " wolf 0 0 Pup\ng " + kMine + " 0.1000 10.0,10.0,0.0 Pup\nq 10.0 10.0 0.0 -\n");
    REQUIRE(b.r.fake.spawns.size() >= 2);
    b.play(3);
    uint32_t pup = 0;
    for (uint32_t id = 1236; id < b.r.fake.next_spawn_id; ++id) if (!destroyed(b, id)) pup = pup ? pup : id;
    if (!pup) {  // it shows up once its creature can be made
        b.spawnable(1);
        b.play(310);
    }
    REQUIRE_MESSAGE(says(b.reply("beastmaster.train"), "Pup trains"), b.host->status(b.id));
    b.reply("beastmaster.trial 1");
    b.play(2);
    size_t standing = 0;
    for (uint32_t id = 1236; id < b.r.fake.next_spawn_id; ++id) standing += !destroyed(b, id) && b.faction(id) == kPlayerAlly;
    CHECK(standing == 0);
    CHECK(says(b.reply("beastmaster.train"), "Pup trains"));  // its training goes on
}

TEST_CASE("trial: a joined player's wave is told on their game's chat; the wheel at the Training Grounds has the open trials") {
    TrialRig b("tr " + kMine + " 60 - -\n");
    press(b, VK_F3);
    const auto w = b.r.fake.wheels.back();
    CHECK(index_of(w.items, "Trial: Novice") >= 0);
    CHECK(index_of(w.items, "Trial: Champion") < 0);
    const int at = index_of(w.items, "Trial: Veteran");
    REQUIRE(at >= 0);
    w.cb(kClient, at, w.user);
    b.play(1);
    CHECK(b.noted("Veteran trial for Fang and Tusk"));
    press(b, VK_F3);
    CHECK(index_of(b.r.fake.wheels.back().items, "End the trial") >= 0);
    place(b.r.fake, 1, -40, 10, 0);
    b.reply("beastmaster.trial stop");
    press(b, VK_F3);
    CHECK(index_of(b.r.fake.wheels.back().items, "Trial") < 0);

    TrialRig c("b 0x00000000000000bb wolf 0 1 Grey\na 0x00000000000000bb Grey\n");
    place(c.r.fake, 2, 5, 10, 0);
    REQUIRE(says(c.reply("beastmaster.trial 1", 2, 0xBB), "trial for Grey"));
    c.spawnable(5);
    c.grounds_at(10);
    c.play(7);
    bool told = false;
    for (const auto& [player, text] : c.r.fake.tells) told |= player == 2u && says(text, "Wave 1 of 2");
    CHECK(told);
    CHECK_FALSE(c.noted("Wave 1 of 2"));
}

TEST_CASE("trial: on the ring wheel the open trials are a ring") {
    TrialRig b("tr " + kMine + " 60 - -\n");
    ring_wheel(b);
    b.spawnable(2);  // the script starts anew: its beasts come again
    b.play(35);
    press(b, VK_F3);
    const std::string t = b.reply("beastmaster.tree");
    CAPTURE(t);
    CHECK(says(t, "|Trial|Novice|Veteran|"));
}

TEST_CASE("trial: the extra a bite deals is the beast's own, never its owner's killing blow; a passive beast fights and takes all of a hit") {
    TrialRig b;
    b.r.fake.settings["beastmaster.tactics"] = "1";
    b.r.fake.settings["beastmaster.xp_credit"] = "1";
    b.begin();
    const auto foes = b.foes();
    REQUIRE(foes.size() == 2u);
    const uint32_t foe = foes[0];
    deliver(b.r.fake, "HitEvent", hit(1235, foe, -10));  // the boar holds it
    b.r.fake.attrs[{foe, EMF_ATTR_HEALTH}] = 3;
    b.r.fake.damages.clear();
    deliver(b.r.fake, "HitEvent", hit(1234, foe, -100));
    REQUIRE(b.r.fake.damages.size() == 1u);  // 5 % more: as much as it has left
    CHECK(b.r.fake.damages[0] == Dealt{1234, foe, 5});
    deliver(b.r.fake, "HitEvent", hit(1234, foe, -5));
    CHECK(b.r.fake.damages.size() == 1u);
    b.r.fake.attrs[{foe, EMF_ATTR_HEALTH}] = 1;
    b.play(1);
    CHECK(destroyed(b, foe));
    b.reply("beastmaster.mode passive");
    b.play(2);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 40;
    b.r.fake.attr_adds.clear();
    deliver(b.r.fake, "HitEvent", hit(foes[1], 1234, -50));
    CHECK_FALSE(b.added(1234, EMF_ATTR_HEALTH, 25));
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}

TEST_CASE("trial: the Orders page has the trials as a list of their own; in one Attack comes first and the end of it is there") {
    TrialRig b("tr " + kMine + " 60 - -\n");
    place(b.r.fake, 1234, 0, 10, 5);
    b.look(1, 0, 10.5, 0, 0);
    b.play(1);
    open_page(b);
    CHECK(first_choice(shown(b)) == "Stay");  // looking at Fang
    const auto texts = shown(b).texts;
    auto at = [&](const std::string& t) { return std::find(texts.begin(), texts.end(), t) - texts.begin(); };
    CHECK(at("Trial...") > at("Go there"));
    CHECK(at("Trial...") < at("Tame"));
    choose(b, "Trial...");
    CHECK(key_of(shown(b), "Champion") == "<none>");
    choose(b, "Novice");
    b.spawnable(20);
    b.grounds_at(10);
    b.play(7);
    CHECK(noted(b, "Wave 1 of 2"));
    place(b.r.fake, 1234, 0, 10, 5);
    open_page(b);
    CHECK(shows(shown(b), "You look at Fang"));
    CHECK(first_choice(shown(b)) == "Attack");
    choose(b, "End the trial");
    b.play(1);
    CHECK(noted(b, "You ended the trial."));
    CHECK(b.foes().empty());
}

TEST_CASE("trial: who had one lets a player who waits there with beasts go first, for half a minute") {
    TrialRig b("b 0x00000000000000bb wolf 0 1 Grey\na 0x00000000000000bb Grey\n");
    const auto stop = [&](uint32_t p, uint64_t a) { return b.reply("beastmaster.trial stop", p, a); };
    REQUIRE(says(b.reply("beastmaster.trial 1"), "a look at the ground"));
    place(b.r.fake, 2, 40, 10, 0);
    stop(1, 0xAA);
    REQUIRE(says(b.reply("beastmaster.trial 1"), "a look at the ground"));  // the other player is 30 m off: nobody waits
    place(b.r.fake, 2, 5, 10, 0);
    b.play(1);
    stop(1, 0xAA);
    CHECK(b.reply("beastmaster.trial 1") == "Another player waits here with their beasts: it is their turn for 30 s.");
    REQUIRE(says(b.reply("beastmaster.trial 1", 2, 0xBB), "trial for Grey"));
    stop(2, 0xBB);
    REQUIRE(says(b.reply("beastmaster.trial 1"), "a look at the ground"));  // now it is the first one's turn
    stop(1, 0xAA);
    b.play(31);
    CHECK(says(b.reply("beastmaster.trial 1"), "a look at the ground"));  // they did not want it
    stop(1, 0xAA);
    b.reply("beastmaster.dismiss all", 2, 0xBB);
    b.play(2);
    CHECK(says(b.reply("beastmaster.trial 1"), "a look at the ground"));  // no beast out: no trial to wait for
}

TEST_CASE("trial: an animal that is gone though nobody hit it comes again, once") {
    TrialRig b;
    b.begin();
    const auto lose = [&](uint32_t id) {
        b.r.fake.components.erase({ecs::CurrentTransform::kHash, id});
        b.r.fake.components.erase({ecs::ScaleComponent::kHash, id});
        b.play(2);
    };
    const auto first = b.r.fake.spawns[1236 - 1234];
    lose(1236);
    REQUIRE(b.foes() == std::vector<uint32_t>{1237, 1238});
    const auto again = b.r.fake.spawns.back();
    CHECK(std::memcmp(again.guid, first.guid, 16) == 0);
    CHECK(again.x == doctest::Approx(first.x));
    CHECK(again.z == doctest::Approx(first.z));
    CHECK(now_of<ecs::Level>(b, 1238).dataStorage[0] == 10);
    CHECK(says(b.saved(), "\ntf 1238 "));
    CHECK_FALSE(says(b.saved(), "\ntf 1236 "));
    lose(1238);  // a second time: it counts
    CHECK(b.foes() == std::vector<uint32_t>{1237});
    deliver(b.r.fake, "HitEvent", hit_event(1234, 1237));
    lose(1237);  // it was fought: beaten
    CHECK(b.foes().empty());
    CHECK(b.noted("Wave 1 is beaten."));
}

TEST_CASE("trial: a beaten animal goes with an effect; one taken away at the end of the trial does not") {
    const char* kBlood = "155a3096-7dbf-429c-b909-4f6096f7e1ec";
    const auto bursts = [&](TrialRig& b) {
        return std::count_if(b.r.fake.spawns.begin(), b.r.fake.spawns.end(), [&](const Fake::Spawn& s) { return spawned_as(s, kBlood); });
    };
    TrialRig b;
    b.r.fake.settings["beastmaster.effects"] = "1";
    b.begin();
    REQUIRE(b.foes().size() == 2);
    const uint32_t foe = b.foes()[0];
    place(b.r.fake, foe, 12, 10, 3);
    deliver(b.r.fake, "HitEvent", hit_event(1234, foe));
    b.r.fake.attrs[{foe, EMF_ATTR_HEALTH}] = 1;
    b.play(1);
    CHECK(destroyed(b, foe));
    REQUIRE(bursts(b) == 1);
    CHECK(b.r.fake.spawns.back().x == doctest::Approx(12));
    CHECK(b.r.fake.spawns.back().z == doctest::Approx(3));
    b.reply("beastmaster.trial stop");
    b.play(1);
    CHECK(b.foes().empty());
    CHECK(bursts(b) == 1);

    TrialRig off;
    off.r.fake.settings["beastmaster.effects"] = "0";
    off.begin();
    off.beat();
    CHECK(bursts(off) == 0);
}

TEST_CASE("trial: with one beast, Novice has one animal a wave") {
    TrialRig b("tr " + kMine + " 60 - -\n");
    b.reply("beastmaster.stay Tusk");
    b.play(2);
    const auto wave1 = [&](const std::string& level) {
        REQUIRE(says(b.reply("beastmaster.trial " + level), "trial for Fang:"));
        b.spawnable(20);
        for (uint32_t id = b.r.fake.next_spawn_id; id < b.r.fake.next_spawn_id + 20; ++id)
            component<ecs::Health>(b.r.fake, id).dataStorage[2] = 100;
        b.grounds_at(10);
        b.play(7);
    };
    wave1("1");
    REQUIRE(b.foes().size() == 1);
    const float whole = now_of<ecs::Health>(b, b.foes()[0]).dataStorage[3];
    CHECK(whole == doctest::Approx(-25));  // a quarter less than its base of 100
    b.beat();
    b.play(12);
    CHECK(b.noted("Wave 2 of 2"));
    CHECK(b.foes().size() == 1);
    b.beat();
    b.play(1);
    CHECK(b.noted("Novice trial won"));
    const auto sizes = [&](const std::string& level) {  // of its waves
        std::vector<size_t> out;
        wave1(level);
        while (!b.foes().empty() && out.size() < 5) {
            out.push_back(b.foes().size());
            b.beat();
            b.play(12);
        }
        return out;
    };
    CHECK(sizes("2") == std::vector<size_t>{1, 2, 2});
    CHECK(b.noted("Veteran trial won"));
    CHECK(sizes("3") == std::vector<size_t>{1, 2, 2});  // the last: one and the leader
    CHECK(b.noted("Champion trial won"));
    CHECK(b.noted(" and a huge aurochs"));
}

// ---- the trial of the day (trial_day.lua) ----
TEST_CASE("trial of the day: open with Novice won, the same for all, another one each dawn, also over a save") {
    TrialRig b;
    CHECK(says(b.reply("beastmaster.trial"), "Today: Wolf pack: only wolves come. Win Novice first."));
    CHECK(b.reply("beastmaster.trial day") == "Win the Novice trial first.");
    TrialRig c("tr " + kMine + " 60 70 -\ntr 0x00000000000000bb 60 - -\ntd 7\n");
    set_daytime(c.r.fake, 5.0);
    c.play(2);
    CHECK(says(c.reply("beastmaster.trial"), "day. Today: Giants: half as many, but huge and tough. At your Veteran strength, a third more points."));
    CHECK(says(c.reply("beastmaster.trial", 2, 0xBB), "Today: Giants: half as many, but huge and tough. At your Novice strength"));
    press(c, VK_F3);
    CHECK(index_of(c.r.fake.wheels.back().items, "Trial: Giants (today)") >= 0);
    set_daytime(c.r.fake, 6.5);
    c.play(2);
    CHECK(says(c.reply("beastmaster.trial"), "Today: One alone: "));
    CHECK(says(c.saved(), "\ntd 8"));
    set_daytime(c.r.fake, 5.5);  // set back a little: no new day
    c.play(2);
    CHECK(says(c.saved(), "\ntd 8"));
    set_daytime(c.r.fake, 20.0);
    c.play(2);
    CHECK(says(c.saved(), "\ntd 9"));  // the dawn it went back over
    set_daytime(c.r.fake, 7.0);  // slept through
    c.play(2);
    CHECK(says(c.saved(), "\ntd 10"));
}

TEST_CASE("trial of the day: at the strength of the highest trial won, a third more points, one reward a day with the others, no best time") {
    TrialRig b("tr " + kMine + " 60 - -\n");
    b.begin("day");
    CHECK(b.noted("Today's trial, Wolf pack: 2 waves in 3 min."));
    REQUIRE(b.foes().size() == 2);
    for (uint32_t id : b.foes()) CHECK(spawned_as(b.r.fake.spawns[id - 1234], "478381c5-585f-4264-b373-dbb1ea596eca"));
    b.win();
    CHECK(b.noted("Today's trial, Wolf pack, won in 0:"));
    CHECK(b.noted("Fang: 4 loyalty points."));
    CHECK(says(b.saved(), "\ntr " + kMine + " 60 - -"));
    CHECK(says(b.saved(), "\ntb " + kMine + " 24.00 Fang"));
    b.begin("1");
    b.win();
    CHECK(b.noted("Fang had a reward today."));
}

TEST_CASE("trial of the day: Giants are half as many, huge and twice as tough; a lone one that was one anyway a little less") {
    TrialRig b("tr " + kMine + " 60 - -\ntd 1\n");
    b.begin("today");
    CHECK(b.noted("Wave 1 of 2: a huge "));
    REQUIRE(b.foes().size() == 1);
    CHECK(now_of<ecs::Health>(b, b.foes()[0]).dataStorage[3] == 100);  // twice its base of 100
    CHECK(now_of<ecs::ScaleComponent>(b, b.foes()[0]).uniformScale == doctest::Approx(1.25 * 1.013));
    b.reply("beastmaster.trial stop");
    b.reply("beastmaster.stay Tusk");
    b.play(2);
    REQUIRE(says(b.reply("beastmaster.trial day"), "for Fang:"));
    component<ecs::Health>(b.r.fake, b.r.fake.next_spawn_id).dataStorage[2] = 100;
    b.grounds_at(10);
    b.play(7);
    REQUIRE(b.foes().size() == 1);
    CHECK(now_of<ecs::Health>(b, b.foes()[0]).dataStorage[3] == 40);
}

TEST_CASE("trial of the day: One alone is for one beast; another that bites costs the extra") {
    TrialRig b("tr " + kMine + " 60 - -\ntd 2\n");
    CHECK(b.reply("beastmaster.trial day") == "Today one beast fights alone: send the others home or tell them to stay.");
    b.reply("beastmaster.stay Tusk");
    b.play(2);
    const auto begin = [&] {
        REQUIRE(says(b.reply("beastmaster.trial day"), "for Fang:"));
        b.spawnable(20);
        for (uint32_t id = b.r.fake.next_spawn_id; id < b.r.fake.next_spawn_id + 20; ++id) component<ecs::Health>(b.r.fake, id);
        b.grounds_at(10);
        b.play(7);
        REQUIRE(b.foes().size() == 1);
    };
    begin();
    deliver(b.r.fake, "HitEvent", hit_event(1235, b.foes()[0]));  // on Stay it only defends itself
    CHECK_FALSE(b.noted("no extra"));
    b.reply("beastmaster.follow Tusk");
    deliver(b.r.fake, "HitEvent", hit_event(1235, b.foes()[0]));
    deliver(b.r.fake, "HitEvent", hit_event(1235, b.foes()[0]));
    CHECK(std::count_if(b.r.fake.notes.begin(), b.r.fake.notes.end(), [](const std::string& n) { return says(n, "Tusk joined in: no extra"); }) == 1);
    b.win();
    CHECK(b.noted("Fang: 3 loyalty points."));
}

TEST_CASE("trial of the day: One alone has one animal a wave, each tougher than the last, and no leader") {
    TrialRig b("tr " + kMine + " 60 70 80\ntd 2\n");
    b.reply("beastmaster.stay Tusk");
    b.play(2);
    REQUIRE(says(b.reply("beastmaster.trial day"), "for Fang:"));
    b.spawnable(20);
    for (uint32_t id = b.r.fake.next_spawn_id; id < b.r.fake.next_spawn_id + 20; ++id) component<ecs::Health>(b.r.fake, id).dataStorage[2] = 100;
    b.grounds_at(10);
    b.play(7);
    for (int more : {20, 30, 40}) {
        REQUIRE(b.foes().size() == 1);
        CHECK(now_of<ecs::Health>(b, b.foes()[0]).dataStorage[3] == more);  // on top of its base of 100
        b.beat();
        b.play(12);
    }
    CHECK(b.noted("Today's trial, One alone, won in"));
}

TEST_CASE("trial of the day: No rest has the next wave at once; Hands off is without the player's own hits") {
    TrialRig b("tr " + kMine + " 60 - -\ntd 3\n");
    b.begin("day");
    b.beat();
    b.play(1);
    CHECK(b.noted("The next comes in 2 s."));
    b.play(3);
    CHECK(b.noted("Wave 2 of 2"));

    TrialRig c("tr " + kMine + " 60 - -\ntd 5\n");
    c.begin("day");
    CHECK_FALSE(c.noted("You may help"));
    deliver(c.r.fake, "HitEvent", hit_event(2, c.foes()[0]));  // a friend may
    CHECK_FALSE(c.noted("no extra"));
    deliver(c.r.fake, "HitEvent", hit_event(1, c.foes()[0]));
    CHECK(c.noted("You struck: no extra from this trial."));
    c.win();
    CHECK(c.noted("Fang: 3 loyalty points."));
}

// ---- 1.35.0: live here (live.lua) and the scenes among the beasts at home (together.lua) ----
namespace {
const std::string kPostMarkGuid = "6d71f70d-602c-4d55-9de2-73e5b84133b5";
std::vector<Fake::Spawn> beasts_shown(BeastRig& b) {  // the spawns that are no mark
    std::vector<Fake::Spawn> out;
    for (const auto& s : b.r.fake.spawns)
        if (!spawned_as(s, kPostMarkGuid.c_str())) out.push_back(s);
    return out;
}
// The moves asked of `id`, as places in r.fake.moves.
std::vector<size_t> walks_of(BeastRig& b, uint32_t id) {
    std::vector<size_t> out;
    for (size_t i = 0; i < b.r.fake.moves.size(); ++i)
        if (b.r.fake.moves[i].o.enemy == id) out.push_back(i);
    return out;
}
// The last move of `id` ends (`status`) with it at (x, z).
void walked(BeastRig& b, uint32_t id, double x, double z, uint32_t status = EMF_MOVE_ARRIVED) {
    const auto w = walks_of(b, id);
    REQUIRE_FALSE(w.empty());
    place(b.r.fake, id, x, 10, z);
    const auto m = b.r.fake.moves[w.back()];
    m.cb(kServer, static_cast<uint32_t>(w.back() + 1), status, m.user);
    b.seconds(1);
}
// Player 1 stands at (x, z) in the base of the flame altar 900 (0, 0), looks along +x and says `what`.
std::string live_at(BeastRig& b, double x, double z, const std::string& what) {
    place(b.r.fake, 1, x, 10, z);
    b.look(1, x, 11.5, z, 90);
    return b.reply("beastmaster.live " + what);
}
// three_beasts in a base without a stable, its flame altar found.
void in_base(BeastRig& b) {
    three_beasts(b);
    flame_altar(b, 900, 0, 0);
    homes_ready(b, 8);
    b.seconds(32);
}
const std::string kFangAt = "lh 0x00000000000000aa 5.00,10.00,5.00,90,0.00,0.00 Fang";
}  // namespace

TEST_CASE("live here: a beast at home lives where its owner stood, without a stable too; it is kept with the world") {
    BeastRig b;
    in_base(b);
    CHECK(b.r.fake.spawns.empty());
    CHECK(says(b.reply("beastmaster.live"), "None of your beasts has a place of its own"));
    CHECK(live_at(b, 5, 5, "Fang") == "Fang lives here now.");
    CHECK(says(b.saved(), kFangAt));
    b.seconds(2);
    REQUIRE(beasts_shown(b).size() == 1);
    CHECK(spawned_as(beasts_shown(b)[0], kWolfTemplate));
    CHECK(beasts_shown(b)[0].x == doctest::Approx(5));
    CHECK(beasts_shown(b)[0].z == doctest::Approx(5));
    const auto g = b.guards();  // it keeps to a mark there
    CHECK(std::count(g.begin(), g.end(), std::make_pair(1234u, 1235u)) >= 1);
    b.seconds(3);
    CHECK(std::abs(last_yaw(b, 1234) - 90) <= 20.5);
    CHECK(says(b.reply("beastmaster.live"), "Fang has its place at 5, 10, 5"));
    CHECK(says(b.reply("beastmaster.home"), "Fang: at its own place at 5, 10, 5"));
    CHECK(b.r.fake.spawns.size() == 2);
    b.r.fake.session = 3;  // the world is loaded again
    b.r.fake.spawns.clear();
    homes_ready(b, 4);
    fire_load(1);
    b.seconds(32);
    REQUIRE(beasts_shown(b).size() == 1);
    CHECK(beasts_shown(b)[0].x == doctest::Approx(5));
    CHECK(says(b.reply("beastmaster.live"), "Fang has its place at 5, 10, 5"));
}

TEST_CASE("live here: with a Large Stable the others live there and it does not; it takes no room there; stable sends it back, on foot") {
    BeastRig b;
    three_beasts(b);
    large_stable(b, 950, 10, 0);
    homes_ready(b, 12);
    b.seconds(32);
    REQUIRE(beasts_shown(b).size() == 3);
    CHECK(live_at(b, 5, 12, "1") == "Fang lives here now.");
    b.seconds(1);
    CHECK(b.r.fake.destroyed.empty());  // it walks there
    REQUIRE(walks_of(b, 1234).size() == 1);
    walked(b, 1234, 5, 12.5);
    CHECK(says(b.reply("beastmaster.home"), "Fang: at its own place at 5, 10, 12"));
    CHECK(says(b.reply("beastmaster.home"), "Tusk: in the Large Stable"));
    CHECK(b.reply("beastmaster.live Fang stable") == "Fang lives in the stable again.");
    CHECK_FALSE(says(b.saved(), "lh "));
    b.seconds(1);
    REQUIRE(walks_of(b, 1234).size() == 2);
    walked(b, 1234, 8.25, 0.95);
    CHECK(says(b.reply("beastmaster.home"), "Fang: in the Large Stable"));
    CHECK_FALSE(destroyed(b, 1234));
    CHECK(destroyed(b, 1237));  // its mark
    CHECK(b.reply("beastmaster.live Fang stable") == "Fang has no place of its own.");
}

TEST_CASE("live here: only in a base, on the ground, a step from another's place, and never a pack beast") {
    BeastRig b;
    in_base(b);
    b.r.fake.path_ok = false;  // no way is narrow
    CHECK(says(live_at(b, 200, 0, "Fang"), "Stand in your base"));
    moving_as(b.r.fake, 1, 4);  // gliding
    place(b.r.fake, 1, 5, 40, 5);
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.live Fang"), "Stand on the ground"));
    moving_as(b.r.fake, 1, 0);
    place(b.r.fake, 1, 5, 10, 5);
    b.seconds(3);
    CHECK(b.reply("beastmaster.live Fang") == "Fang lives here now.");
    CHECK(live_at(b, 5.5, 5, "Tusk") == "Fang lives here: go a step aside.");
    CHECK(live_at(b, 7, 5, "Tusk") == "Tusk lives here now.");
    CHECK(says(b.reply("beastmaster.live Nobody"), "No such beast"));
    b.reply("beastmaster.give packllama");
    CHECK(says(live_at(b, 15, 5, "Pack Llama"), "a pack beast has no place at home"));
    b.r.fake.settings["beastmaster.home_beasts"] = "false";
    CHECK(says(live_at(b, 15, 5, "Rex"), "the setting is off"));
}

TEST_CASE("live here: not in a door: the game is asked about the way there, and the answer comes as a message") {
    for (const bool narrow : {true, false}) {
        CAPTURE(narrow);
        BeastRig b;
        in_base(b);
        for (int i = 0; i <= 5; ++i) {
            place(b.r.fake, 1, i, 10, 5);
            b.seconds(1);
        }
        b.r.fake.paths.clear();
        CHECK(b.reply("beastmaster.live Fang") == "You look whether there is room.");
        REQUIRE(b.r.fake.paths.size() == 1u);
        EmfPathResult res{};
        res.size = sizeof res;
        res.status = narrow ? EMF_PATH_NO_PATH : EMF_PATH_FOUND;
        res.reaches = narrow ? 0 : 1;
        res.length = 2;
        EmfPathPoint pts[2] = {};
        res.count = narrow ? 0 : 2;
        b.r.fake.paths[0].cb(kServer, 1, &res, pts, b.r.fake.paths[0].user);
        b.seconds(1);
        CHECK(b.noted(narrow ? "It would block the way here" : "Fang lives here now."));
        CHECK(says(b.saved(), "lh ") != narrow);
    }
}

TEST_CASE("live here: it rests round its spot; one that strolled off walks back first, and is put there when it cannot") {
    RollRig b;
    b.roll(0.0);
    in_base(b);
    live_at(b, 5, 5, "Fang");
    b.r.fake.path_ok = false;
    b.seconds(2);
    place(b.r.fake, 1, 20, 10, 5);
    place(b.r.fake, 1234, 6, 10, 6);  // near it
    b.seconds(6);
    CHECK(asleep(b, 1234));
    CHECK(b.r.fake.moves.empty());
    b.seconds(40);
    REQUIRE(awake(b, 1234));
    place(b.r.fake, 1234, 9, 10, 5);  // 4 m off when its stroll ends
    b.seconds(16);
    CHECK_FALSE(asleep(b, 1234));
    REQUIRE(walks_of(b, 1234).size() == 1);
    CHECK((b.r.fake.moves[0].o.flags & EMF_MOVE_PEACEFUL_ALL) != 0);
    CHECK(b.r.fake.moves[0].points[0].x == doctest::Approx(2));  // it stops about 3 m short of its point
    SUBCASE("it gets there") {
        walked(b, 1234, 5.3, 5);
        CHECK(moves_to(b, 1234, 5, 5) == 0);
    }
    SUBCASE("it is stuck") {
        walked(b, 1234, 9, 5, EMF_MOVE_STUCK);
        CHECK(moves_to(b, 1234, 5, 5) >= 1);
        place(b.r.fake, 1234, 5, 10, 5);
    }
    b.seconds(2);
    CHECK(asleep(b, 1234));
    CHECK(walks_of(b, 1234).size() == 1);
}

TEST_CASE("live here: it guards its place as the beasts of a Large Stable guard theirs") {
    BeastRig b;
    in_base(b);
    live_at(b, 5, 5, "Fang");
    b.seconds(2);
    creature(b, 70, 9, 9, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1));
    b.seconds(1);
    REQUIRE(orders_of(b, 1234).size() == 1);
    CHECK(orders_of(b, 1234)[0].target == 70u);
    CHECK(b.noted("Your beasts at home defend your base."));
    b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;
    b.seconds(1);
    CHECK(b.guards().back() == std::make_pair(1234u, 1235u));
}

TEST_CASE("live here: the place is let go when a player stands where its flame altar was and none is near for 90 s; from afar it stays") {
    BeastRig b;
    in_base(b);
    b.r.fake.path_ok = false;
    CHECK(live_at(b, 40, 0, "Fang") == "Fang lives here now.");
    b.seconds(2);
    remove_entity(b.r.fake, 900);
    place(b.r.fake, 1, 300, 10, 0);  // away: the world there is not loaded
    place(b.r.fake, 2, 400, 10, 0);
    b.seconds(300);
    CHECK(says(b.saved(), "lh "));
    place(b.r.fake, 1, 40, 10, 0);  // at the place, 40 m from where the altar stood
    b.seconds(130);
    CHECK(says(b.saved(), "lh "));
    place(b.r.fake, 1, 10, 10, 0);
    b.seconds(60);
    CHECK(says(b.saved(), "lh "));
    SUBCASE("gone") {
        b.seconds(40);
        CHECK_FALSE(says(b.saved(), "lh "));
        CHECK(b.noted("The base Fang lived in is gone: it lives in the stable again."));
        CHECK(destroyed(b, 1234));
    }
    SUBCASE("another one is built near") {
        flame_altar(b, 901, 60, 0);
        b.seconds(120);
        CHECK(says(b.saved(), "lh "));
    }
}

TEST_CASE("live here: a joined player gives a beast its place by chat and from the wheel; it is only theirs") {
    BeastRig b({}, true);
    ring_wheel(b);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    flame_altar(b, 900, 0, 0);
    homes_ready(b, 8);
    b.seconds(32);
    place(b.r.fake, 2, 20, 10, 5);
    CHECK(says(b.reply("beastmaster.live Fang", 2, 0xBB), "No such beast"));
    CHECK(b.reply("beastmaster.live Tusk", 2, 0xBB) == "Tusk lives here now.");
    CHECK(says(b.saved(), "lh 0x00000000000000bb 20.00,10.00,5.00,"));
    place(b.r.fake, 2, 25, 10, 5);
    take_sent(b, 0);
    take_sent(b, 2);
    press_client(b, VK_F3, /*keep=*/true);
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    g_held[VK_F3] = false;
    CHECK(says(b.reply("beastmaster.tree"), "|Live here|Grey lives here|Tusk lives here"));
    b.reply("beastmaster.tree_pick Grey lives here");
    relay_up(b, 2, 0xBB);
    CHECK(says(b.saved(), "lh 0x00000000000000bb 25.00,10.00,5.00,"));
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}

TEST_CASE("live here: Live here is on the ring wheel only in a base; the card of one with a place has the way back") {
    BeastRig b;
    ring_wheel(b);
    in_base(b);
    press(b, VK_F3);
    CHECK(says(b.reply("beastmaster.tree"), "|Live here|Fang lives here|Tusk lives here|Rex lives here"));
    b.reply("beastmaster.tree_pick Tusk lives here");
    b.seconds(1);
    CHECK(b.noted("Tusk lives here now."));
    place(b.r.fake, 1, 200, 10, 0);
    b.seconds(1);
    press(b, VK_F3);
    CHECK_FALSE(says(b.reply("beastmaster.tree"), "Live here"));
    place(b.r.fake, 1, 0, 10, 0);
    at_stable(b);
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(row_at(shown(b), "live") < 0);
    click(b, "tab.stable");
    click(b, "beast.Tusk");
    CHECK(text_at(shown(b), "live") == "Back to the stable");
    click(b, "live");
    CHECK(shows(shown(b), "Tusk lives in the stable again."));
    CHECK_FALSE(says(b.saved(), "lh "));
}

TEST_CASE("live here: lines that are none are skipped, a gift leaves its place, and one out or training comes to it later") {
    BeastRig b;
    const std::string fang = "b 0x00000000000000aa wolf 0 0 Fang\n";
    for (const char* bad : {"5,10,5,90,0", "5,10,x,90,0,0", "5,10,5,90,0,0,1", "1e9,10,5,90,0,0", "99999999,10,5,90,0,0", "5,10,5,90,0,", "nan,1,1,1,1,1"}) {
        CAPTURE(bad);
        home_save(b, fang + "lh 0x00000000000000aa " + bad + " Fang\n");
        CHECK(says(b.reply("beastmaster.live"), "None of your beasts"));
        ++b.r.fake.session;
    }
    home_save(b, fang + "a 0x00000000000000aa Fang\nlh 0x00000000000000aa 5.00,10.00,5.00,90,0.00,0.00 Fang\n");
    CHECK(says(b.reply("beastmaster.live"), "Fang has its place at 5, 10, 5"));
    flame_altar(b, 900, 0, 0);
    b.seconds(32);
    next_beast(b, b.r.fake.next_spawn_id);
    const std::string called = b.reply("beastmaster.call Fang");
    CAPTURE(called);
    CHECK(live_at(b, 12, 5, "Fang") == "Fang lives here now: it comes when you dismiss it.");
    CHECK(says(b.reply("beastmaster.list"), "out"));
    b.reply("beastmaster.dismiss Fang");
    place(b.r.fake, 2, 13, 10, 5);
    REQUIRE(says(b.reply("beastmaster.gift Fang"), "You offer Fang"));
    b.reply("beastmaster.accept", 2, 0xBB);
    CHECK_FALSE(says(b.saved(), "lh "));
}

TEST_CASE("together: an owner who was away for 5 min or more is met by their beasts, which go home when they walk on") {
    for (const int away : {400, 100}) {
        CAPTURE(away);
        BeastRig b;
        home_three(b);
        place(b.r.fake, 1, 200, 10, 0);
        b.seconds(away);
        homes_ready(b, 6);
        b.r.fake.moves.clear();
        place(b.r.fake, 1, 10, 10, 11);  // 10 m before the stable
        b.seconds(4);
        const uint32_t first = 1237;
        if (away < 300) {
            CHECK(b.r.fake.moves.empty());
            continue;
        }
        REQUIRE(b.r.fake.moves.size() == 3);
        for (uint32_t id = first; id < first + 3; ++id) REQUIRE(walks_of(b, id).size() == 1);
        walked(b, first, 10, 8);
        CHECK(asleep(b, first));
        CHECK(std::abs(last_yaw(b, first)) < 1.0);  // it looks at them
        CHECK(says(b.reply("beastmaster.home"), "Fang: in the Large Stable at 10, 10, 0, with you"));
        b.seconds(3);
        CHECK(asleep(b, first));
        place(b.r.fake, 1, 10, 10, 14);
        b.seconds(1);
        CHECK(awake(b, first));
        for (uint32_t i = 0; i < 3; ++i) {
            if (i > 0) walked(b, first + i, 10, 7);  // they come too late: their owner went on
            CHECK(walks_of(b, first + i).size() == 2);
            walked(b, first + i, b.r.fake.spawns[3 + i].x, b.r.fake.spawns[3 + i].z);
        }
        CHECK_FALSE(says(b.reply("beastmaster.home"), "Fang: in the Large Stable at 10, 10, 0, with you"));
    }
}

TEST_CASE("together: a pet keeps one that came to its owner; a hit there ends the scene at once") {
    BeastRig b;
    with_offers(b.r.api);
    home_three(b);
    place(b.r.fake, 1, 200, 10, 0);
    b.seconds(400);
    homes_ready(b, 6);
    place(b.r.fake, 1, 10, 10, 11);
    b.seconds(4);
    const uint32_t first = 1237;
    walked(b, first, 10, 8);
    pet(b, 1, first);
    b.seconds(17);  // past the 15 s
    CHECK(asleep(b, first));
    creature(b, 70, 14, 6, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(70, 1));
    b.seconds(1);
    CHECK(awake(b, first));
    CHECK(orders_of(b, first).size() == 1);
}

TEST_CASE("together: the nearest beast that is up greets a player who comes near, whoever's it is, once in 3 min") {
    BeastRig b;
    home_three(b);
    place(b.r.fake, 2, 10, 10, 6);  // player 2, 5 m before the stable's beasts
    b.seconds(1);
    REQUIRE(b.r.fake.moves.size() == 1);
    const uint32_t id = b.r.fake.moves[0].o.enemy;
    walked(b, id, 10, 3);
    CHECK(std::abs(last_yaw(b, id)) < 1.0);
    CHECK(awake(b, id));
    CHECK(says(b.reply("beastmaster.home"), "greeting somebody"));
    b.seconds(7);
    CHECK_FALSE(says(b.reply("beastmaster.home"), "greeting somebody"));
    const size_t n = b.r.fake.moves.size();
    place(b.r.fake, 2, 40, 10, 6);
    b.seconds(5);
    place(b.r.fake, 2, 10, 10, 6);
    b.seconds(5);
    CHECK(b.r.fake.moves.size() == n);
}

TEST_CASE("together: with the setting off nobody greets, comes or lies beside another") {
    BeastRig b({{"home_scenes", "false"}});
    home_three(b);
    place(b.r.fake, 2, 10, 10, 6);
    b.seconds(3);
    place(b.r.fake, 1, 200, 10, 0);
    b.seconds(400);
    homes_ready(b, 6);
    place(b.r.fake, 1, 10, 10, 11);
    b.seconds(4);
    CHECK(b.r.fake.moves.empty());
}

TEST_CASE("together: one that came to a player in a narrow way goes home at once") {
    RollRig b;
    b.roll(0.99);  // the longest first stroll: they are up when their owner comes
    home_three(b);
    for (int i = 0; i <= 4; ++i) {
        place(b.r.fake, 1, 10, 10, 10 - i);
        b.seconds(1);
    }
    b.seconds(1);
    REQUIRE(b.r.fake.moves.size() == 1);
    const uint32_t id = b.r.fake.moves[0].o.enemy;
    b.r.fake.paths.clear();
    walked(b, id, 10, 7);
    CAPTURE(b.reply("beastmaster.home"));
    REQUIRE(b.r.fake.paths.size() == 1);
    EmfPathResult res{};
    res.size = sizeof res;
    res.status = EMF_PATH_NO_PATH;
    b.r.fake.paths[0].cb(kServer, 1, &res, nullptr, b.r.fake.paths[0].user);
    b.seconds(2);
    CHECK(walks_of(b, id).size() == 2);
    CHECK(says(b.reply("beastmaster.home"), "on its way back"));
}

TEST_CASE("together: two of one family have spots side by side in a Large Stable, rest there facing one way and get up together") {
    RollRig b;
    b.roll(0.0);
    home_save(b, "b 0x00000000000000aa wolf 0 0 A\nb 0x00000000000000aa boar 0 0 B\nb 0x00000000000000aa white_wolf 0 0 C\n");
    large_stable(b, 950, 10, 0);
    homes_ready(b, 3);
    b.seconds(32);
    const auto s = b.r.fake.spawns;
    REQUIRE(s.size() == 3);
    CHECK(std::abs(s[0].x - s[2].x) < 1.3);  // A and C, though B is between them in the list
    CHECK(std::abs(s[0].x - s[1].x) > 2);
    b.seconds(7);
    CHECK(asleep(b, 1234));
    CHECK(asleep(b, 1236));
    CHECK(last_yaw(b, 1234) == doctest::Approx(last_yaw(b, 1236)));
}

TEST_CASE("together: one with its own place goes to rest beside one of its family that rests near") {
    RollRig b;
    b.roll(0.0);
    home_save(b, "b 0x00000000000000aa wolf 0 0 A\nb 0x00000000000000aa wolf 0 0 B\n"
                 "lh 0x00000000000000aa 5.00,10.00,5.00,0,0.00,0.00 A\n");
    b.r.fake.path_ok = false;
    flame_altar(b, 900, 0, 0);
    homes_ready(b, 8);
    place(b.r.fake, 1, 20, 10, 20);
    b.seconds(42);
    REQUIRE(asleep(b, 1234));
    REQUIRE(live_at(b, 8, 5, "B") == "B lives here now.");
    place(b.r.fake, 1, 20, 10, 20);
    b.seconds(9);
    const uint32_t other = 1236;
    REQUIRE(walks_of(b, other).size() == 1);
    walked(b, other, 6.6, 5);
    CHECK(asleep(b, other));
    CHECK(says(b.reply("beastmaster.home"), "B: at its own place at 8, 10, 5, lying beside another"));
    bool up = false;
    for (int i = 0; i < 60 && !up; ++i) {
        b.seconds(1);
        up = !says(b.reply("beastmaster.home"), "lying beside another");
    }
    CHECK(up);
}

TEST_CASE("together: a parent at home stays by the Breeding Den while its young one lives there") {
    BreedRig b(std::string("w ") + kAcc + " 40.00 20.0,10.0,0.0 Pip\nd 20.0 10.0 0.0 -\nf " + kAcc + " wolf:Rex,wolf:Gone Pip\n");
    den(b, 970, 20, 0);
    large_stable(b, 950, 10, 0);
    homes_ready(b, 9);
    for (int i = 0; i < 90 && b.r.fake.moves.empty(); ++i) b.seconds(1);
    REQUIRE_FALSE(b.r.fake.moves.empty());
    const uint32_t rex = b.r.fake.moves[0].o.enemy;
    for (const auto& m : b.r.fake.moves) CHECK(m.o.enemy == rex);  // Luna is no parent of it
    const auto& p = b.r.fake.moves[0].points[0];
    CHECK(p.x > 19);
    walked(b, rex, 19.3, 3.6);
    CHECK(says(b.reply("beastmaster.home"), "Rex: in the Large Stable at 10, 10, 0, with its young one"));
    CHECK(asleep(b, rex));
    CHECK(moves_to(b, rex, b.r.fake.spawns[0].x, b.r.fake.spawns[0].z) == 0);
    b.seconds(130);  // it strolls by the Den, and lies down there again
    CHECK(walks_of(b, rex).size() >= 2);
    bool with = false;  // the walks are at random: it may be on one just now
    for (int i = 0; i < 90 && !with; ++i) {
        with = says(b.reply("beastmaster.home"), "with its young one");
        if (!with) b.seconds(1);
    }
    CHECK(with);
}

// ---- 1.35.0, reviewed: live here and the scenes ----
namespace {
// What the game's TestTransform is: a place, and nothing of a creature.
void as_marks(BeastRig& b, uint32_t first, uint32_t last) {
    for (uint32_t id = first; id <= last; ++id)
        for (const uint32_t h : {ecs::Faction::kHash, ecs::Level::kHash, ecs::SpawnTime::kHash, ecs::DynamicEnemy01BehaviorState::kHash})
            b.r.fake.components.erase({h, id});
}
void beast_body(BeastRig& b, uint32_t id) {  // it runs a beast's animation graph
    auto g = guid_bytes(kWolfGraph);
    g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
    b.r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, id}] = g;
}
const std::string kReload = "local wild_mod = require(\"wild\")\n";
}  // namespace

TEST_CASE("left: after a reload of the script the marks it had in the world are taken out, those of Stay and Guard too") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    home_save(b, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000aa boar 0 0 Tusk\na 0x00000000000000aa Tusk\n" + kFangAt + "\n");
    flame_altar(b, 900, 0, 0);
    homes_ready(b, 8);
    b.seconds(34);
    REQUIRE(b.r.fake.spawns.size() == 2);
    REQUIRE(spawned_as(b.r.fake.spawns[1], kPostMarkGuid.c_str()));
    as_marks(b, 1235, 1235);
    const std::string called = b.reply("beastmaster.call Tusk");
    REQUIRE_MESSAGE(says(called, "comes"), called, b.host->status(b.id));
    b.seconds(1);
    b.reply("beastmaster.stay");
    b.seconds(1);
    uint32_t post = 0;
    for (size_t i = 2; i < b.r.fake.spawns.size(); ++i)
        if (spawned_as(b.r.fake.spawns[i], kPostMarkGuid.c_str())) post = 1234 + static_cast<uint32_t>(i);
    REQUIRE(post != 0);
    as_marks(b, post, post);
    const uint32_t next = b.r.fake.next_spawn_id;
    SUBCASE("a reload") {
        homes_ready(b, 6);
        b.edit_main(kReload, "-- reloaded\n");
        b.seconds(3);
        CHECK(destroyed(b, 1235));
        CHECK(destroyed(b, post));
        CHECK(destroyed(b, 1234));  // the beast, wherever it was
        CHECK_FALSE(says(b.saved(), " 1235 "));
    }
    SUBCASE("another world: the ids are others'") {
        homes_ready(b, 6);
        b.r.fake.session = 9;
        fire_load(1);
        b.seconds(3);
        CHECK_FALSE(destroyed(b, 1235));
        CHECK_FALSE(destroyed(b, post));
    }
    SUBCASE("a creature on the mark's id") {
        component<ecs::Faction>(b.r.fake, 1235).faction = static_cast<emf::gen::FactionType>(kWildBeast);
        b.edit_main(kReload, "-- reloaded\n");
        b.seconds(3);
        CHECK_FALSE(destroyed(b, 1235));
    }
    CHECK(next >= 1236);
}

TEST_CASE("left: a beast at home that went to its owner, out of the stable's reach, is taken out after a reload too") {
    BeastRig b;
    home_three(b);
    b.seconds(2);
    for (uint32_t id : {1234u, 1235u, 1236u}) beast_body(b, id);
    place(b.r.fake, 1234, 10, 10, 13);  // 13 m before the stable, with its owner
    homes_ready(b, 3);
    b.edit_main(kReload, "-- reloaded\n");
    b.seconds(33);
    for (uint32_t id : {1234u, 1235u, 1236u}) CHECK(destroyed(b, id));
    CHECK(b.r.fake.spawns.size() == 6);
}

TEST_CASE("live here: while the game looks whether there is room, a beast given away or sent back does not get the place") {
    for (const bool gift : {true, false}) {
        CAPTURE(gift);
        BeastRig b;
        in_base(b);
        for (int i = 0; i <= 5; ++i) {
            place(b.r.fake, 1, i, 10, 5);
            b.seconds(1);
        }
        if (!gift) {
            b.r.fake.path_ok = false;
            REQUIRE(says(live_at(b, 20, 5, "Fang"), "lives here now"));
            b.r.fake.path_ok = true;
            for (int i = 0; i <= 5; ++i) {
                place(b.r.fake, 1, i, 10, 5);
                b.seconds(1);
            }
        }
        place(b.r.fake, 2, 6, 10, 5);
        if (gift) REQUIRE(says(b.reply("beastmaster.gift Fang"), "You offer Fang"));
        b.r.fake.paths.clear();
        REQUIRE(b.reply("beastmaster.live Fang") == "You look whether there is room.");
        if (gift) b.reply("beastmaster.accept", 2, 0xBB);
        else CHECK(b.reply("beastmaster.live Fang stable") == "Fang lives in the stable again.");
        b.seconds(8);
        CHECK_FALSE(says(b.saved(), "lh "));
        CHECK_FALSE(b.noted("Fang lives here now."));
    }
}

TEST_CASE("live here: the beasts of a base that is gone are named in one message") {
    BeastRig b;
    in_base(b);
    b.r.fake.path_ok = false;
    live_at(b, 5, 5, "Fang");
    live_at(b, 9, 5, "Tusk");
    live_at(b, 13, 5, "Rex");
    b.seconds(2);
    remove_entity(b.r.fake, 900);
    b.seconds(130);
    CHECK_FALSE(says(b.saved(), "lh "));
    CHECK(b.noted("The base Fang, Tusk and Rex lived in is gone: they live in the stable again."));
    CHECK_FALSE(b.noted("The base Tusk"));
    CHECK_FALSE(b.noted("The base Fang lived"));
}

TEST_CASE("together: a while in a friend's base does not count as at home") {
    BeastRig b;
    home_save(b, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000bb wolf 0 0 Grey\n"
                 "lh 0x00000000000000aa 5.00,10.00,5.00,0,0.00,0.00 Fang\n"
                 "lh 0x00000000000000bb 500.00,10.00,5.00,0,500.00,0.00 Grey\n");
    flame_altar(b, 900, 0, 0);
    flame_altar(b, 901, 500, 0);
    homes_ready(b, 12);
    b.seconds(40);
    place(b.r.fake, 1, 495, 10, 20);  // in player 2's base
    b.seconds(400);
    homes_ready(b, 6);
    b.r.fake.moves.clear();
    place(b.r.fake, 1, 5, 10, 17);
    b.seconds(4);
    REQUIRE(b.r.fake.moves.size() == 1);  // Fang comes
    CHECK(b.r.fake.moves[0].points[0].z > 12);
}

TEST_CASE("live here: a wheel without rings has it too, in a base only; those without a place come first") {
    BeastRig b;
    in_base(b);
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1u);
    auto w = b.r.fake.wheels.back();
    const int at = index_of(w.items, "Tusk lives here");
    REQUIRE(at >= 0);
    CHECK(index_of(w.items, "Fang lives here") >= 0);
    w.cb(kServer, at, w.user);
    b.seconds(1);
    CHECK(says(b.saved(), "lh "));
    place(b.r.fake, 1, 10, 10, 10);
    press(b, VK_F3);
    w = b.r.fake.wheels.back();
    CHECK(index_of(w.items, "Tusk lives here") > index_of(w.items, "Rex lives here"));
    place(b.r.fake, 1, 200, 10, 0);
    press(b, VK_F3);
    CHECK(index_of(b.r.fake.wheels.back().items, "Rex lives here") < 0);
}

TEST_CASE("live here: the ring has room for those without a place when twelve others have one") {
    BeastRig b({{"collection_max", "20"}});
    ring_wheel(b);
    std::string save;
    for (int i = 0; i < 14; ++i) save += "b 0x00000000000000aa wolf 0 0 W" + std::to_string(i) + "x\n";
    for (int i = 0; i < 12; ++i)
        save += "lh 0x00000000000000aa " + std::to_string(20 + 2 * i) + ".00,10.00,5.00,0,0.00,0.00 W" + std::to_string(i) + "x\n";
    home_save(b, save);
    flame_altar(b, 900, 0, 0);
    homes_ready(b, 40);
    b.seconds(32);
    press(b, VK_F3);
    const std::string tree = b.reply("beastmaster.tree");
    CHECK(says(tree, "W12x lives here"));
    CHECK(says(tree, "W13x lives here"));
}

TEST_CASE("live here: a place stays through a name, a call and a fall; one released leaves nothing") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
    in_base(b);
    b.r.fake.path_ok = false;
    live_at(b, 5, 5, "Fang");
    homes_ready(b, 20);
    b.seconds(2);
    b.reply("beastmaster.rename Fang Old Fang");
    CHECK(says(b.saved(), "90,0.00,0.00 Old Fang"));
    CHECK(b.r.fake.destroyed.empty());
    REQUIRE(says(b.reply("beastmaster.call Old Fang"), "comes"));
    CHECK(destroyed(b, 1234));  // never two of it
    b.seconds(2);
    CHECK(destroyed(b, 1235));  // its mark
    b.reply("beastmaster.dismiss Old Fang");
    b.seconds(2);
    CHECK(says(b.reply("beastmaster.home"), "Old Fang: at its own place"));
    const uint32_t shown = b.r.fake.next_spawn_id - 2;
    b.r.fake.attrs[{shown, EMF_ATTR_HEALTH}] = 0;
    deliver(b.r.fake, "EntityDiedEvent", died_event(shown));
    b.seconds(3);
    CHECK(destroyed(b, shown));
    CHECK(destroyed(b, shown + 1));
    b.seconds(62);
    CHECK(says(b.reply("beastmaster.home"), "Old Fang: at its own place"));
    CHECK(says(b.saved(), "lh "));
    at_stable(b);
    b.seconds(1);
    const size_t spawned = b.r.fake.spawns.size();
    b.reply("beastmaster.release Old Fang");
    b.reply("beastmaster.release Old Fang");
    b.seconds(3);
    CHECK_FALSE(says(b.saved(), "Old Fang"));
    CHECK(b.r.fake.spawns.size() == spawned);
    CHECK(destroyed(b, 1234 + static_cast<uint32_t>(spawned) - 1));
    CHECK(destroyed(b, 1234 + static_cast<uint32_t>(spawned) - 2));
}

// Four players in one base, 32 beasts at home: 20 at places of their own, 12 in three Large Stables.
TEST_CASE("speed: a base with four players and 32 beasts at home, 20 of them at places of their own") {
    BusyWorld b(21000, 2200, 800);
    stable_prop(b, 951, 30, 10, 10, kLargeOwnStableModel);
    stable_prop(b, 952, 30, 10, -10, kLargeOwnStableModel);
    place(b.r.fake, 4, 20, 10, 0);
    std::string save;
    const char* kinds[] = {"wolf", "boar", "hound", "sabretooth"};
    int n = 0;
    for (const char* a : {"0x00000000000000aa", "0x00000000000000bb", "0x00000000000000cc", "0x00000000000000dd"})
        for (int i = 0; i < 8; ++i) {
            const std::string name = "H" + std::to_string(i) + "of" + std::string(a + 16);
            save += std::string("b ") + a + " " + kinds[i % 4] + " 0 0 " + name + "\n";
            if (i < 5) {
                char at[64];
                std::snprintf(at, sizeof at, "%.2f,10.00,%.2f,0,0.00,0.00", 5.0 + 4 * (n % 5), -20.0 + 4 * (n / 5));
                save += std::string("lh ") + a + " " + at + " " + name + "\n";
                ++n;
            }
        }
    write(b.data, save + "s 1\n");
    b.r.fake.session = 3;
    fire_load(1);
    b.play(2);
    b.ready(400);
    const bool show = std::getenv("BM_STEP_COST") != nullptr;
    StepCount count(*b.host, b.id);
    count.watch = show;
    b.play(2400, &count);
    std::string text = b.reply("beastmaster.home") + "\n" + b.reply("beastmaster.home", 4, 0xDD) + count.text("the base at rest");
    if (show) std::printf("%s", text.c_str());
    INFO(text);
    CHECK(count.worst.calls < 2700);
    CHECK(count.parts["home"].worst.calls < 1400);
    CHECK(count.worst.lua < 180000);
    CHECK(count.average(&StepCost::calls) < 430);
    CHECK(count.average(&StepCost::fields) < 130);
    count.clear();
    place(b.r.fake, BusyWorld::kHitters, 12, 10, -12);  // two monsters come into the base
    place(b.r.fake, BusyWorld::kHitters + 1, 14, 10, -12);
    b.play(600, &count);
    text = count.text("monsters in the base");
    if (show) std::printf("%s", text.c_str());
    INFO(text);
    CHECK(count.worst.calls < 1500);
    CHECK(count.worst.lua < 110000);
    CHECK(count.average(&StepCost::calls) < 270);
    CHECK(count.average(&StepCost::fields) < 100);
}

// The same world with four players and one player's beasts only: none out or at home, then four out that fight two monsters.
TEST_CASE("speed: a world where nothing goes on, and one with four beasts out in a fight") {
    BusyWorld b(21000, 2200, 800);
    const bool show = std::getenv("BM_STEP_COST") != nullptr;
    auto begin = [&](const std::string& save, uint64_t session) {
        write(b.data, save + "s 1\n");
        b.r.fake.session = session;
        fire_load(1);
        b.play(2);
        b.ready(400);
    };
    begin("b 0x00000000000000dd wolf 0 0 Far\n", 3);
    StepCount count(*b.host, b.id);
    count.watch = show;
    b.play(600);  // the first searches of the world are over
    count.clear();
    b.play(2400, &count);
    std::string text = count.text("nothing goes on");
    if (show) std::printf("%s", text.c_str());
    INFO(text);
    CHECK(count.worst.calls < 900);
    CHECK(count.average(&StepCost::calls) < 250);
    CHECK(count.average(&StepCost::fields) < 15);

    std::string save = "m 0x00000000000000dd aggressive\n";
    const char* kinds[] = {"wolf", "boar", "hound", "sabretooth"};
    for (const char* kind : kinds)
        save += std::string("b 0x00000000000000dd ") + kind + " 0 1 F" + kind + "\na 0x00000000000000dd F" + kind +
                "\nh 0x00000000000000dd 1700 1 50 F" + kind + "\n";
    begin(save, 4);
    b.play(600);
    REQUIRE(b.fighter(3) != 0);
    count.clear();
    b.play(2400, &count);
    text = count.text("four beasts out in a fight");
    if (show) std::printf("%s", text.c_str());
    INFO(text);
    CHECK(count.worst.calls < 2800);
    CHECK(count.average(&StepCost::calls) < 300);
    CHECK(count.average(&StepCost::fields) < 100);
}

TEST_CASE("live here: one in training, of an unknown kind or whose pack is missing keeps its place and leaves no mark there") {
    BeastRig b;
    b.r.fake.missing_templates.insert(guid_bytes(kHomeAurochs));
    const std::string at = ",90,0.00,0.00 ";
    std::string save = "b 0x00000000000000aa wolf 0 0 Fang\ng 0x00000000000000aa 0.5000 40.0,10.0,0.0 Fang\n"
                       "b 0x00000000000000aa no_such_kind 0 0 Odd\nb 0x00000000000000aa aurochs 0 0 Bull\n";
    const char* names[] = {"Fang", "Odd", "Bull"};
    for (int i = 0; i < 3; ++i) save += "lh 0x00000000000000aa " + std::to_string(5 + 4 * i) + ".00,10.00,5.00" + at + names[i] + "\n";
    home_save(b, save);
    flame_altar(b, 900, 0, 0);
    homes_ready(b, 8);
    b.seconds(60);
    CHECK(b.r.fake.spawns.empty());
    CHECK(says(b.reply("beastmaster.live"), "Odd has its place at 9, 10, 5"));
    CHECK(says(b.saved(), "5.00,10.00,5.00" + at + "Fang"));
    CHECK(says(b.saved(), "9.00,10.00,5.00" + at + "Odd"));
    CHECK(says(b.saved(), "13.00,10.00,5.00" + at + "Bull"));
    press(b, VK_F3);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
}

TEST_CASE("live here: two bases side by side, a neighbour's too: one altar gone moves nobody, and who leaves takes their beasts along") {
    BeastRig b;
    home_save(b, "b 0x00000000000000aa wolf 0 0 Fang\nb 0x00000000000000bb wolf 0 0 Grey\n");
    flame_altar(b, 900, 0, 0);
    flame_altar(b, 901, 60, 0);
    homes_ready(b, 12);
    b.seconds(32);
    b.r.fake.path_ok = false;
    CHECK(live_at(b, 25, 5, "Fang") == "Fang lives here now.");
    place(b.r.fake, 2, 25.5, 10, 5);
    CHECK(says(b.reply("beastmaster.live Grey", 2, 0xBB), "Fang lives here: go a step aside."));
    place(b.r.fake, 2, 29, 10, 5);
    CHECK(b.reply("beastmaster.live Grey", 2, 0xBB) == "Grey lives here now.");
    b.seconds(3);
    REQUIRE(beasts_shown(b).size() == 2);
    place(b.r.fake, 1, 10, 10, 0);
    remove_entity(b.r.fake, 900);
    b.seconds(200);
    CHECK(says(b.saved(), "lh 0x00000000000000aa 25.00,10.00,5.00,90,60.00,0.00 Fang"));
    CHECK(beasts_shown(b).size() == 2);
    place(b.r.fake, 2, 900, 10, 0);
    b.seconds(3);
    int gone = 0;
    for (uint32_t id = 1234; id < 1238; ++id) gone += destroyed(b, id);
    CHECK(gone == 2);  // Grey and its mark
    CHECK_FALSE(destroyed(b, 1234));
}

TEST_CASE("live here: said twice, and a second place at once: one beast, one mark") {
    BeastRig b;
    in_base(b);
    b.r.fake.path_ok = false;
    live_at(b, 5, 5, "Fang");
    live_at(b, 5, 5, "Fang");
    b.seconds(2);
    live_at(b, 15, 5, "Fang");
    live_at(b, 25, 5, "Fang");
    live_at(b, 25, 5, "Fang");
    b.seconds(1);
    walked(b, 1234, 25, 5);
    b.seconds(20);
    CHECK(beasts_shown(b).size() == 1);
    int marks = 0;
    for (size_t i = 0; i < b.r.fake.spawns.size(); ++i)
        marks += spawned_as(b.r.fake.spawns[i], kPostMarkGuid.c_str()) && !destroyed(b, 1234 + static_cast<uint32_t>(i));
    CHECK(marks == 1);
}

TEST_CASE("trial: the beasts at home stay out of it, unless one of its animals bites them") {
    TrialRig b("b " + kMine + " wolf 0 0 Rex\nlh " + kMine + " 5.00,10.00,5.00,90,0.00,0.00 Rex\n");
    uint32_t rex = 0;
    for (size_t i = 0; i < b.r.fake.spawns.size(); ++i) {
        const auto& s = b.r.fake.spawns[i];
        if (!spawned_as(s, kPostMarkGuid.c_str()) && s.x == doctest::Approx(5) && s.z == doctest::Approx(5)) rex = 1234 + static_cast<uint32_t>(i);
    }
    REQUIRE(rex != 0);
    const uint32_t foe = b.r.fake.next_spawn_id;
    b.begin();
    deliver(b.r.fake, "HitEvent", hit(foe, 1, -5));
    b.play(2);
    CHECK(orders_of(b, rex).empty());
    CHECK_FALSE(b.noted("Your beasts at home defend"));
    deliver(b.r.fake, "HitEvent", hit(foe, rex, -5));
    b.play(2);
    REQUIRE_FALSE(orders_of(b, rex).empty());
    CHECK(orders_of(b, rex)[0].target == foe);
}

TEST_CASE("orders page: Live here is a list of its own, after the beasts to call") {
    BeastRig b;
    in_base(b);
    place(b.r.fake, 1, 5, 10, 5);
    open_page(b);
    const auto texts = shown(b).texts;
    auto at = [&](const std::string& t) {
        for (size_t i = 0; i < texts.size(); ++i)
            if (texts[i].rfind(t, 0) == 0) return i;
        return texts.size();
    };
    CHECK(at("Live here...") < at("Mode ("));
    CHECK(at("Live here...") > at("Call"));
    choose(b, "Live here...");
    choose(b, "Fang lives here");
    b.seconds(8);  // the game says whether the way there is narrow
    CHECK(b.noted("Fang lives here now."));
}

TEST_CASE("orders page: Live here is in it also when the ring has no room for it") {
    TrialRig b;
    ring_wheel(b);
    // before the first stable the ring has an entry that says how to make one: seven stand before Live here
    write(b.data, "b " + kMine + " wolf 0 1 Fang\nb " + kMine + " wolf 0 0 Pip\na " + kMine + " Fang\n");
    b.r.fake.session = 3;
    fire_load(1);
    b.play(33);
    b.spawnable(20);
    const std::string called = b.reply("beastmaster.call Fang");
    CAPTURE(called);
    b.play(8);
    press(b, VK_F3);
    const std::string ring = b.reply("beastmaster.tree");
    CAPTURE(ring);
    CHECK(says(ring, "Trial"));
    CHECK_FALSE(says(ring, "Live here"));
    open_page(b);
    CHECK(shows(shown(b), "Live here..."));
}

TEST_CASE("finds: the rare snakes hunt, as the snake does") {
    BeastRig b;
    int n = 0;
    for (const char* s : {"snake", "crimson_snake", "golden_snake", "albino_snake"}) {
        CHECK(says(b.reply(std::string("beastmaster.give ") + s), "added"));
        const std::string said = b.reply("beastmaster.job " + std::to_string(++n) + " hunt");
        CHECK_MESSAGE(says(said, "what it is best at."), said);
    }
}

TEST_CASE("nature: Hunter's card says which animals it is for") {
    BeastRig b(kNatures);
    three_beasts(b);
    at_stable(b);
    b.reply("beastmaster.nature Fang calm hunter");
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "Hunter: +10 % damage to wild animals that can be tamed"));
}

TEST_CASE("orders page: without a beast that fights it has no Attack, Mode, Trial or Live here, in a base at a Training Grounds too") {
    for (const char* save : {"s 1\n", "b 0x00000000000000aa packllama 0 0 Dolly\ns 1\n"}) {
        CAPTURE(save);
        BeastRig b;
        b.spawnable(3);
        write(b.data, save);
        b.r.fake.session = 2;
        fire_load(1);
        flame_altar(b, 900, 0, 0);
        training_grounds(b, 960, 10, 0);
        b.seconds(33);
        const bool llama = std::string(save).size() > 5;
        if (llama) REQUIRE(says(b.reply("beastmaster.pack"), "comes"));
        b.seconds(1);
        open_page(b);
        for (const char* no : {"Attack", "Mode", "Trial", "Live here", "End the trial"}) CHECK_MESSAGE(key_of(shown(b), no) == "<none>", no);
        CHECK(first_choice(shown(b)) == "Tame (weakened)");
        choose(b, "Tame");
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    }
}

// ---- deeds and titles (deeds.lua): what a beast did, and "Fang the Guardian" ----
namespace {
// Fang the wolf (1234) out beside player 1, with the line `dd` (its fields between the account and the name) in the save.
struct DeedRig : BeastRig {
    int session = 1;
    explicit DeedRig(const std::string& dd = "", std::map<std::string, std::string> settings = {}, const std::string& more = "")
        : BeastRig(std::move(settings)) {
        write(data, "b " + kMine + " wolf 0 0 Fang\na " + kMine + " Fang\ns 1\ntd 12\n" + more +
                        (dd.empty() ? "" : "dd " + kMine + " " + dd + " Fang\n"));
        r.fake.session = 2;
        fire_load(1);
        seconds(1);
        next_beast(*this, 1234);
        REQUIRE(says(reply("beastmaster.call Fang"), "comes"));
        health(100);
        seconds(1);
    }
    void health(float n) {  // the owner's, of 100
        r.fake.attrs[{1, EMF_ATTR_HEALTH}] = n;
        r.fake.attrs[{1, EMF_ATTR_MAX_HEALTH}] = 100;
    }
    void beats(uint32_t foe, bool boss = false) {
        creature(*this, foe, 0, 10, kSkeletonFoe);
        if (boss) component<ecs::Boss>(r.fake, foe);
        deliver(r.fake, "HitEvent", hit_event(1234, foe));
        r.fake.components.erase({ecs::Boss::kHash, foe});  // gone with its death
        deliver(r.fake, "EntityDiedEvent", died_event(foe));
        seconds(1);
    }
};
}  // namespace

TEST_CASE("deeds: foes, bosses, foes beaten beside an owner who is nearly down, and falls are counted and saved") {
    DeedRig b;
    b.beats(70);
    CHECK(says(b.saved(), "\ndd " + kMine + " 12+ - foes:1,run:1,best:1 Fang"));
    b.beats(71, true);
    b.health(24);
    b.beats(72);
    b.health(25);  // a quarter: not nearly down
    b.beats(73);
    CHECK(says(b.saved(), "foes:4,boss:1,saved:1,run:4,best:4 Fang"));
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.seconds(1);
    CHECK(says(b.saved(), "foes:4,boss:1,saved:1,falls:1,best:4 Fang"));
    const std::string said = b.reply("beastmaster.title Fang");
    CAPTURE(said);
    CHECK(says(said, "Together for at least 0 days"));
    CHECK(says(said, "Beaten: 4 foes, 1 boss"));
    CHECK(says(said, "Falls: 1 (0 foes since the last)"));
    CHECK(says(said, "[ ] the Slayer: help to beat 5 bosses (1/5)"));
}

TEST_CASE("deeds: with its owner far away and nearly down, a foe is not one beaten beside them") {
    DeedRig b;
    b.health(10);
    creature(b, 70, 0, 10, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 70));
    place(b.r.fake, 1, 0, 10, 45);
    deliver(b.r.fake, "EntityDiedEvent", died_event(70));
    b.seconds(1);
    CHECK(says(b.saved(), " - foes:1,run:1,best:1 Fang"));
}

TEST_CASE("deeds: the first title is told and worn at once, over the beast and in the list; the next one is chosen") {
    DeedRig b("3 - foes:200,boss:4,run:98,best:98", {{"beast_markers", "1"}});
    CHECK(b.reply("beastmaster.title Fang the slayer") == "Fang is not the Slayer yet: help to beat 5 bosses (4/5).");
    b.beats(70, true);
    b.seconds(10);
    CHECK(b.noted("Fang earned a title: the Slayer. It is Fang the Slayer now."));
    CHECK(says(b.saved(), "dd " + kMine + " 3 slayer foes:201,boss:5,run:99,best:99 Fang"));
    CHECK(says(b.reply("beastmaster.list"), "1. Fang the Slayer - wolf, loyalty"));
    const auto* m = sent_to(b.r.fake, 1, "beastmaster:beast.1234");
    REQUIRE(m != nullptr);
    CHECK(m->text == "Fang the Slayer");
    b.beats(71);
    b.seconds(10);
    CHECK(b.noted("Fang earned a title: the Unfallen. Choose it on its card."));
    CHECK(says(b.reply("beastmaster.list"), "Fang the Slayer"));
    CHECK(b.reply("beastmaster.title Fang unfallen") == "It is Fang the Unfallen now.");
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));  // a fall takes no title away
    b.seconds(1);
    CHECK(says(b.reply("beastmaster.list"), "Fang the Unfallen"));
    CHECK(says(b.reply("beastmaster.title Fang"), "Together for 9 days"));
    CHECK(b.reply("beastmaster.title Fang none") == "Fang goes without a title.");
    CHECK(says(b.reply("beastmaster.list"), "1. Fang - wolf"));
    CHECK(says(b.reply("beastmaster.title Nobody slayer"), "Say which beast"));
    CHECK(says(b.reply("beastmaster.title"), "Say which beast"));
}

TEST_CASE("deeds: a title chosen away stays away over a save, also when another is earned") {
    DeedRig b("3 none foes:499,boss:5");
    b.beats(70);
    CHECK(says(b.saved(), "3 none foes:500,boss:5"));
    CHECK(says(b.reply("beastmaster.list"), "1. Fang - wolf"));
}

TEST_CASE("deeds: with four titles it is the Renowned too; the card shows all and its button goes round them") {
    BeastRig b;
    write(b.data, "b " + kMine + " wolf 0 0 Fang\nb " + kMine + " packllama 0 0 Llama\ns 1\ntd 40\ndd " + kMine +
                      " 10 mighty foes:1214,boss:12,saved:3,falls:9,best:140,trials:8,champion:1 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    at_stable(b);
    press(b, kE);
    click(b, "beast.Fang");
    CHECK(shows(shown(b), "the Mighty - "));
    CHECK(shows(shown(b), "Deeds: 1214 foes, 12 bosses, 9 falls"));
    CHECK(shows(shown(b), "Title: the Mighty"));
    bool told = false;
    for (const auto& t : shown(b).tips)
        told = told || (says(t, "Together for 30 days\n") && says(t, "\n[x] the Renowned") && says(t, "(3/10)") &&
                        says(t, "Trials won: 8, young ones: 0\n"));
    CHECK(told);
    for (const char* next : {"the Renowned", "none", "the Champion", "the Slayer", "the Unfallen", "the Mighty"}) {
        click(b, "title");
        CHECK_MESSAGE(shows(shown(b), std::string("Title: ") + next), next);
    }
    click(b, "beast.Llama");
    CHECK_FALSE(shows(shown(b), "Deeds: "));
    CHECK_FALSE(shows(shown(b), "Title: "));
}

TEST_CASE("deeds: a line that is damaged or from a newer version harms nothing") {
    for (const char* line : {"x y z", "-1 slayer boss:99999999999999999999", "5 lord foes:3,medals:4", "+ - foes:-5", "99 - -"}) {
        CAPTURE(line);
        DeedRig b(line);
        b.beats(70);
        CHECK(says(b.reply("beastmaster.title Fang"), "Beaten: "));
        CHECK(says(b.saved(), "\ndd " + kMine));
    }
}

TEST_CASE("deeds: a trial counts for the beasts that bit and still stand; the Champion trial gives its title") {
    TrialRig b("tr " + kMine + " 60 70 -\n");
    b.begin("champion");
    b.win();
    b.play(10);
    CHECK(says(b.saved(), " champion trials:1,champion:1 Fang"));
    CHECK_FALSE(says(b.saved(), "trials:1 Tusk"));  // it bit nothing
    CHECK(says(b.reply("beastmaster.list"), "Fang the Champion - wolf"));
    b.play(30);
    b.begin("1");
    b.win();
    CHECK(says(b.saved(), " champion trials:2,champion:1 Fang"));
}

TEST_CASE("deeds: a young one counts for both parents; three make an Elder; it knows its own first day") {
    BreedRig b("td 7\ndd " + kMine + " 2 - young:2 Rex\n");
    den(b, 970, 10, 0);
    b.seconds(32);
    b.pair();
    b.hours(24);
    b.seconds(10);
    const std::string s = b.saved();
    CAPTURE(s);
    CHECK(says(s, " 2 elder young:3 Rex"));
    CHECK(says(s, " - young:1 Luna the Grey"));
    CHECK(says(b.reply("beastmaster.title Wolf"), "Together for "));
    CHECK_FALSE(says(b.reply("beastmaster.title Wolf"), "at least"));
    CHECK(b.reply("beastmaster.title Luna the Grey the Elder") == "Luna the Grey is not the Elder yet: have 3 young ones (1/3).");
}

TEST_CASE("deeds: a beast given away keeps what it did and its title; its days with its new owner begin") {
    DeedRig b("3 guardian foes:40,saved:10,run:40,best:40");
    place(b.r.fake, 2, 3, 10, 0);
    b.look(2, 3, 10.5, 0, 0);
    b.reply("beastmaster.gift Fang");
    REQUIRE(says(b.reply("beastmaster.accept", 2, 0xBB), "is yours now"));
    b.seconds(1);
    CHECK(says(b.saved(), "dd 0x00000000000000bb 12 guardian foes:40,saved:10,run:40,best:40 Fang"));
}

TEST_CASE("deeds: another player who inspects a beast with a title reads its name") {
    DeedRig b("3 guardian saved:10");
    creature(b, 1234, 0, 4, 11);
    b.look(2, 0, 10.5, 0, 0);
    CHECK(says(b.reply("beastmaster.inspect", 2, 0xBB), "Fang the Guardian: another player's wolf."));
}

TEST_CASE("deeds: loyalty 10 says what is left to do") {
    DeedRig b("", {}, "y " + kMine + " 449 Fang\n");
    b.beats(70);
    CHECK(b.noted("Fang reached loyalty 10: a talent point to spend at a stable. That is the highest. Its card shows the titles it can earn."));
}

TEST_CASE("deeds: sixty beasts with a long story keep the save small, and a joined player's window still fits its message") {
    int beasts = 0;
    SUBCASE("sixty (more than a stable holds)") { beasts = 60; }
    SUBCASE("as many as the settings allow") { beasts = 29; }
    LookRig b(true, {{"natures", "1"}, {"happiness", "1"}, {"armour", "1"}, {"collection_max", "16"}});
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    std::string data;
    const std::string bb = " 0x00000000000000bb ";
    for (int i = 0; i < beasts; ++i) {
        const std::string name = "Bartholomew-the-" + std::to_string(1000 + i);
        data += "b" + bb + "stormcrest 0 0 " + name + "\ny" + bb + "450 " + name + "\ndd" + bb +
                "1000+ renowned foes:12345,boss:123,saved:123,falls:123,run:1234,best:1234,trials:123,champion:12,young:12 " + name + "\n";
    }
    write(b.data, data + "s 1\ntd 2000\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    at_stable(b);
    b.seconds(2);
    Fake::Off o = *last_offer(b, 960);
    o.cb(kServer, 2, 960, o.user);
    relay_down(b, 2);
    b.look("ev click beast.Bartholomew-the-1000");
    relay_up(b, 2, 0xBB);
    const auto sent = wins(sent_to(b, 2));
    if (beasts < 60) {
        REQUIRE_FALSE(sent.empty());
        CHECK(sent.back().size() <= 16384u);
        CHECK(kiln_has(sent.back(), "the Renowned - "));
        CHECK(kiln_has(sent.back(), "\"model\":"));
    }
    b.reply("beastmaster.title Bartholomew-the-1000 none", 2, 0xBB);  // saves
    b.seconds(1);
    size_t bytes = 0;
    std::istringstream lines(b.saved());
    for (std::string l; std::getline(lines, l);) bytes += l.rfind("dd ", 0) == 0 ? l.size() + 1 : 0;
    CHECK(bytes > 100u * static_cast<size_t>(beasts));
    CHECK(bytes < 180u * static_cast<size_t>(beasts));
}

TEST_CASE("deeds: a foe that gets its boss bar only in the fight is a boss all the same") {
    DeedRig b;
    creature(b, 70, 0, 10, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 70));
    b.seconds(2);
    component<ecs::BossHealthBar>(b.r.fake, 70);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 70));
    b.r.fake.components.erase({ecs::BossHealthBar::kHash, 70});
    deliver(b.r.fake, "EntityDiedEvent", died_event(70));
    b.seconds(1);
    CHECK(says(b.saved(), "foes:1,boss:1,run:1,best:1 Fang"));
}

TEST_CASE("breeding: a damaged count of owed treats does not stop the mod, stay in the save or give more than 999") {
    for (const std::string count : {"99999999999999999999", "0", "3000000000", "600"}) {
        CAPTURE(count);
        CareRig b({{"breeding", "1"}});
        const std::string away = "bt 0x00000000000000cc wolf " + count + "\n", mine = "bt " + kMine + " wolf " + count + "\n";
        write(b.data, "b " + kMine + " wolf 0 0 Rex\n" + away + away + mine + mine + "s 1\n");
        b.r.fake.session = 2;
        fire_load(1);
        b.seconds(15);
        b.reply("beastmaster.rename Rex Max");
        b.seconds(2);
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
        CHECK(says(b.saved(), " Max"));
        CHECK_FALSE(says(b.saved(), "bt " + kMine));
        if (count == "0") {
            CHECK(b.r.fake.gives.empty());
            CHECK_FALSE(says(b.saved(), "bt "));
        } else {
            REQUIRE(b.r.fake.gives.size() == 1u);
            CHECK(b.r.fake.gives[0].count == 999u);
            CHECK_MESSAGE(says(b.saved() + "\n", "bt 0x00000000000000cc wolf 999\n"), b.saved());
        }
    }
}

TEST_CASE("breeding: owed treats the game refuses are tried again after 1, 5, 30 and then every 60 s, and stay owed") {
    CareRig b({{"breeding", "1"}});
    b.edit_main("local wild_mod = require(\"wild\")\n", "do local real = emf.give\n"
        "emf.give = function(...) emf.log(\"treats tried\") return real(...) end end\nlocal wild_mod = require(\"wild\")\n");
    write(b.data, "b " + kMine + " wolf 0 0 Rex\nbt " + kMine + " wolf 3\ns 1\n");
    b.r.fake.session = 2;
    b.r.fake.give_fails.insert(1);
    fire_load(1);
    const auto tries = [&] {
        return std::count_if(b.r.fake.log.begin(), b.r.fake.log.end(),
                             [](const std::string& l) { return l.find("treats tried") != std::string::npos; });
    };
    b.seconds(25);
    CHECK(tries() == 3);
    b.seconds(30);
    CHECK(tries() == 4);
    b.seconds(120);
    CHECK(tries() == 6);
    CHECK(says(b.saved(), "bt " + kMine + " wolf 3"));
    b.r.fake.give_fails.clear();
    b.seconds(65);
    REQUIRE(b.r.fake.gives.size() == 1u);
    CHECK(b.r.fake.gives[0].count == 3u);
    CHECK_FALSE(says(b.saved(), "bt "));
}

TEST_CASE("armour look: one refused change is tried again and takes the look from no other beast") {
    ArmourLook b;
    const std::string mine = " " + kMine + " ";
    write(b.data, "b" + mine + "white_wolf 0 0 Fang\nh" + mine + "0 1 1.0000 Fang\nb" + mine + "white_wolf 0 0 Snow\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    next_beast(b, 1234);
    REQUIRE(says(b.reply("beastmaster.call Fang"), "comes"));
    b.seconds(11);
    b.well(1234);
    next_beast(b, 1235);
    REQUIRE(says(b.reply("beastmaster.call Snow"), "comes"));
    b.seconds(6);
    for (uint32_t id : {1234u, 1235u}) b.well(id);
    b.spawnable(4);
    b.reply("beastmaster.armour hide Snow");
    b.r.fake.spawn_fails = true;
    b.paid(kFur, 10);
    SUBCASE("for a moment") {}
    SUBCASE("for a while") { b.seconds(30); }
    b.r.fake.spawn_fails = false;
    b.seconds(65);
    CHECK_FALSE(destroyed(b, 1234));  // Fang keeps its armour
    CHECK(destroyed(b, 1235));
    CHECK(b.last(kWhiteWolfHide));    // Snow has its
    CHECK(b.spawns() == 3u);
}

TEST_CASE("armour look: a body the game does not have is asked for three times, out and at home") {
    for (const bool home : {false, true}) {
        CAPTURE(home);
        ArmourLook b;
        b.edit_main("local wild_mod = require(\"wild\")\n", "do local real = emf.spawn\n"
            "emf.spawn = function(w, t, ...) if t == \"" + std::string(kWhiteWolfHide) + "\" then emf.log(\"hide tried\") end "
            "return real(w, t, ...) end end\nlocal wild_mod = require(\"wild\")\n");
        b.r.fake.missing_templates.insert(guid_bytes(kWhiteWolfHide));
        if (home) {
            home_save(b, "b " + kMine + " white_wolf 0 0 Fang\nh " + kMine + " 0 1 1.0000 Fang\n");
            large_stable(b, 950, 10, 0);
            homes_ready(b, 2);
            b.seconds(32);
        } else {
            b.out("0 1 1.0000");
        }
        b.seconds(30);
        CHECK(std::count_if(b.r.fake.log.begin(), b.r.fake.log.end(),
                            [](const std::string& l) { return l.find("hide tried") != std::string::npos; }) == 3);
        CHECK(b.spawns() == 1u);
        CHECK(b.last(kWhiteWolf));
        CHECK(b.host->status(b.id) == "running");
    }
}

TEST_CASE("armour look: a foe the beast bit before it changed its look counts for its loyalty and its deeds") {
    ArmourLook b;
    b.out("");
    b.seconds(6);
    creature(b, 900, 0, 8, kSkeletonFoe);
    deliver(b.r.fake, "HitEvent", hit_event(1234, 900));
    b.reply("beastmaster.armour hide Fang");
    b.paid(kFur, 10);
    b.well(1234);
    b.seconds(8);
    REQUIRE(b.spawns() == 2u);
    REQUIRE(destroyed(b, 1234));
    deliver(b.r.fake, "EntityDiedEvent", died_event(900));  // it bled, or its owner beat it
    b.seconds(1);
    CHECK(says(b.saved(), "y " + kMine + " 1 Fang"));
    CHECK(says(b.saved(), "foes:1,run:1,best:1 Fang"));
}

TEST_CASE("armour look: the health of the body a beast had is not kept up on the creature that gets its id") {
    for (const bool home : {false, true}) {
        CAPTURE(home);
        ArmourLook b;
        if (home) {
            home_save(b, "b 0x00000000000000aa white_wolf 0 0 Fang\ny 0x00000000000000aa 450 Fang\n");
            large_stable(b, 950, 10, 0);
            homes_ready(b, 2);
            b.seconds(32);
        } else {
            b.out("");
            b.seconds(6);
        }
        REQUIRE(b.spawns() == 1u);
        component<ecs::Health>(b.r.fake, 1234).dataStorage[2] = 100;
        b.seconds(1);
        REQUIRE(now_of<ecs::Health>(b, 1234).dataStorage[3] != 0);
        b.reply("beastmaster.armour hide Fang");
        const EmfItemsRequest t = b.r.fake.takes.back();
        t.cb(kServer, t.entity, t.item, t.count, t.count, t.user);
        for (int i = 0; i < 180 && !destroyed(b, 1234); ++i) one_step(b);
        REQUIRE(destroyed(b, 1234));
        creature(b, 1234, 60, 60, kWildBeast);  // the game gives the id out again
        component<ecs::Health>(b.r.fake, 1234).dataStorage[2] = 85;
        b.seconds(3);
        CHECK(now_of<ecs::Health>(b, 1234).dataStorage[3] == 0);
    }
}

// ---- 1.37.0: a script reload within a second of a spawn; the words for a kind; who is sent home is told ----
namespace {
// Creature `id` as the game has it a moment after its spawn: the wolf's graph, guarding `guard`.
void newborn(BeastRig& b, uint32_t id, uint32_t guard, const char* graph = kWolfGraph) {
    auto g = guid_bytes(graph);
    g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
    b.r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, id}] = g;
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, id).guardEntityId.id = guard;
}
}  // namespace

TEST_CASE("reload: a beast called or changed a moment before the script loads anew leaves no second creature") {
    for (const bool look : {false, true}) {
        CAPTURE(look);
        ArmourLook b;
        uint32_t body = 1234;
        if (look) {
            b.out("");
            b.seconds(6);
            b.reply("beastmaster.armour hide Fang");
            const EmfItemsRequest t = b.r.fake.takes.back();
            t.cb(kServer, t.entity, t.item, t.count, t.count, t.user);
            for (int i = 0; i < 90 && b.spawns() < 2; ++i) one_step(b);
            REQUIRE(b.spawns() == 2u);
            body = 1235;
        } else {
            write(b.data, "b " + kMine + " white_wolf 0 0 Fang\n");
            b.r.fake.session = 2;
            fire_load(1);
            b.seconds(1);
            next_beast(b, 1234);
            REQUIRE(says(b.reply("beastmaster.call Fang"), "comes"));
        }
        CHECK_FALSE(says(b.saved(), "v " + kMine + " " + std::to_string(body) + " "));  // its SpawnTime was not read yet
        CHECK(says(b.saved(), " " + std::to_string(body) + " new,white_wolf,"));
        newborn(b, body, 1);
        std::smatch at;  // spawned when the game says it was, if that was known
        const std::string kept = b.saved();
        REQUIRE(std::regex_search(kept, at, std::regex(" new,white_wolf,.*,(\\d+)")));
        if (at[1] != "0") live_of<ecs::SpawnTime>(b, body).spawnTime.value = std::stoll(at[1]);
        next_beast(b, b.r.fake.next_spawn_id);
        b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
        b.seconds(5);
        CHECK(std::count(b.r.fake.destroyed.begin(), b.r.fake.destroyed.end(), body) == 1);
        CHECK(says(b.reply("beastmaster.list"), "loyalty 1, out"));
        CHECK_FALSE(says(b.saved(), " new,"));
        CHECK(says(b.saved(), "v " + kMine + " "));
    }
}

TEST_CASE("reload: a jackal just called is known on its pack's own graph copy and, from an older pack, on the game's; its bite does what it did") {
    for (const char* graph : {"b7e4d1a6-2c93-4f58-9d07-5e1c8a30f6a1", kWolfGraph, kBoarGraph}) {
        CAPTURE(graph);
        BeastRig b({{"home_beasts", "0"}, {"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
        b.reply("beastmaster.give jackal");
        next_beast(b, 1234, 0.6f);
        REQUIRE(says(b.reply("beastmaster.call 1"), "comes"));
        newborn(b, 1234, 1, graph);
        REQUIRE(says(b.saved(), " 1234 new,jackal,"));
        b.spawnable(3);
        b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
        b.seconds(3);
        CHECK(destroyed(b, 1234) == (graph != kBoarGraph));  // a boar is not that jackal
        CHECK(b.host->status(b.id) == "running");
    }
    AbilityRig bites("jackal");
    bites.bite();
    CHECK(bites.r.fake.buff_asks.size() == 1u);
}

TEST_CASE("reload: a creature on the id of a beast just called stays when anything says that it is not that beast") {
    BeastRig b({{"home_beasts", "0"}, {"call_cooldown_s", "0"}, {"call_mana_pct", "0"}, {"slot2_level", "1"}});
    b.reply("beastmaster.give wolf");
    b.reply("beastmaster.give wolf");
    bool ours = false;
    const auto call = [&](uint32_t id) {
        next_beast(b, id);
        REQUIRE(says(b.reply("beastmaster.call Wolf"), "comes"));
        newborn(b, id, 1);
    };
    uint32_t id = 1234;
    SUBCASE("it is that beast") {
        call(id);
        ours = true;
    }
    SUBCASE("it guards another player") {
        call(id);
        newborn(b, id, 2);
    }
    SUBCASE("it guards nobody") {
        call(id);
        newborn(b, id, 0);
    }
    SUBCASE("a wild one") {
        call(id);
        component<ecs::Faction>(b.r.fake, id).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    }
    SUBCASE("another kind") {
        call(id);
        auto g = guid_bytes(kBoarGraph);
        g.resize(ecs::AnimationGraphResourceComponent2::kSize, 0);
        b.r.fake.templates[{ecs::AnimationGraphResourceComponent2::kHash, id}] = g;
    }
    SUBCASE("far from the place") {
        call(id);
        place(b.r.fake, id, 40, 10, 0);
    }
    SUBCASE("a player") {
        call(id);
        component<ecs::PlayerState>(b.r.fake, id);
    }
    SUBCASE("the game's time is known: spawned at another time") {
        call(id);
        b.seconds(3);  // the first beast's SpawnTime gives the clock
        id = b.r.fake.next_spawn_id;
        next_beast(b, id);
        REQUIRE(says(b.reply("beastmaster.call 2"), "comes"));
        newborn(b, id, 1);
        REQUIRE_FALSE(says(b.saved(), ",0\n"));
        live_of<ecs::SpawnTime>(b, id).spawnTime.value = kSpawnNs + 60000000000LL;
    }
    SUBCASE("another load of the world") {
        call(id);
        b.r.fake.session = 9;
    }
    REQUIRE(says(b.saved(), " " + std::to_string(id) + " new,wolf,"));
    b.spawnable(3);
    if (b.r.fake.session == 9) {
        fire_load(1);
    } else {
        b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    }
    b.seconds(3);
    CHECK(destroyed(b, id) == ours);
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("reload: a beast tamed a moment before the script loads anew is known by its SpawnTime at once") {
    BeastRig b({{"home_beasts", "0"}});
    b.look(1, 0, 10.5, 0, 0);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
    component<ecs::SpawnTime>(b.r.fake, 50).spawnTime.value = kSpawnNs;
    REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
    for (int i = 0; i < 300 && !says(b.saved(), "wolf 0 1 Wolf"); ++i) one_step(b);
    CHECK(says(b.saved(), "v " + kMine + " 50 " + std::to_string(kSpawnNs) + " Wolf"));
}

TEST_CASE("words: no text a player reads has a kind's id in it, whatever the kind") {
    const std::string mod = slurp(std::filesystem::path(EMF_SOURCE_DIR) / "mods/beastmaster/mod.json");
    const std::regex key("\"beastmaster\\.(\\w+)\""), id_word("[a-z]+_[a-z]+|pack(llama|camel|mule)");
    std::set<std::string> kinds{"packllama", "packcamel", "packmule"};
    for (std::sregex_iterator it(mod.begin(), mod.end(), key), end; it != end; ++it) kinds.insert((*it)[1].str());
    REQUIRE(kinds.size() > 50u);
    for (const std::string& kind : kinds) {
        CAPTURE(kind);
        BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}, {"natures", "1"}, {"happiness", "1"}, {"armour", "1"},
                    {"abilities", "1"}, {"tactics", "1"}, {"welcome", "1"}, {"markers", "1"}});
        b.r.fake.item_names = {{0x21, "Food_T1_raw_bad_meat_LeanMeat"}, {0x22, "Food_T1_raw_fruit_Red_Berries"},
                               {0x23, "Food_T2_raw_bad_meat_Game"}};
        const std::string mine = " " + kMine + " ";
        write(b.data, "b" + mine + kind + " 0 0 Rex\ny" + mine + "450 Rex\nb" + mine + kind + " 0 0 Luna\ny" + mine + "450 Luna\nb " +
                          "0x00000000000000bb " + kind + " 0 0 Grey\n");
        b.r.fake.session = 2;
        fire_load(1);
        b.seconds(1);
        next_beast(b, 1234);
        std::vector<std::string> said{b.reply("beastmaster.call Rex")};
        place(b.r.fake, 1234, 0, 10, 3);
        b.look(1, 0, 10.5, 0, 0);
        b.seconds(2);
        for (const char* c : {"list", "call Rex", "inspect", "talents Rex", "title Rex", "mode Rex", "mode", "stay", "follow", "ride Rex", "treat Rex",
                              "armour hide Rex", "repair Rex", "track", "find", "find Rex hunt", "pair Rex with Luna", "pair", "train Rex", "train",
                              "journal", "live Rex", "share Rex", "gift Rex", "news", "threat", "home", "idle", "slots", "guide", "whistle", "attack",
                              "aside", "trial", "dismiss Rex", "call Rex"})
            said.push_back(b.reply(std::string("beastmaster.") + c));
        if (kind.rfind("pack", 0) != 0) said.push_back(b.reply("beastmaster.journal " + std::regex_replace(kind, std::regex("_"), " ")));
        at_stable(b);
        b.seconds(2);
        b.reply("beastmaster.open");
        press(b, VK_F3);
        press(b, VK_NEXT);
        b.reply("beastmaster.orders");
        b.r.fake.missing_templates.clear();
        b.r.fake.spawn_fails = true;  // the kind's pack is not there
        b.seconds(1);
        said.push_back(b.reply("beastmaster.dismiss"));
        said.push_back(b.reply("beastmaster.call Luna"));
        b.seconds(5);
        const auto add = [&](const std::vector<std::string>& v) { said.insert(said.end(), v.begin(), v.end()); };
        add(b.r.fake.notes);
        add(b.r.fake.replies);
        add(b.r.fake.broadcasts);
        for (const auto& [p, t] : b.r.fake.tells) said.push_back(t);
        for (const auto& [i, t] : b.r.fake.hud) said.push_back(t);
        for (const auto& list : {b.r.fake.windows, b.r.fake.window_updates})
            for (const auto& w : list) {
                said.push_back(w.title);
                add(w.texts);
                add(w.tips);
            }
        for (const auto& w : b.r.fake.wheels) {
            said.push_back(w.title);
            add(w.items);
        }
        for (const auto& o : b.r.fake.offers) said.push_back(o.text);
        for (const auto& [i, m] : b.r.fake.markers) said.push_back(m.text);
        for (const auto& [p, m] : b.r.fake.markers_sent) said.push_back(m.text);
        CHECK(said.size() > 60u);
        CHECK_FALSE(b.r.fake.windows.empty());
        std::set<std::string> bad;
        for (const std::string& t : said)
            if (std::regex_search(t, id_word)) bad.insert(t);
        for (const std::string& t : bad) CHECK_MESSAGE(false, t);
        REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    }
}

TEST_CASE("reload: with the same places open every beast that was out comes back, and nobody is sent home") {
    for (const bool stabled : {false, true}) {
        CAPTURE(stabled);
        BeastRig b({{"home_beasts", "0"}, {"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});
        set_level(b, 1, 30);  // four places
        std::string data;
        for (const char* n : {"Fang", "Tusk", "Rex", "Moss"})
            data += "b " + kMine + " wolf 0 1 " + n + "\n" + (stabled ? "a " + kMine + " " + n + "\n" : "");
        write(b.data, data + (stabled ? "s 1\n" : ""));
        b.spawnable(8);
        b.r.fake.session = 2;
        fire_load(1);
        b.seconds(3);
        REQUIRE(b.r.fake.spawns.size() == 4u);
        for (int i = 0; i < 2; ++i) {
            if (i == 1) component<ecs::Level>(b.r.fake, 1).dataStorage[0] = 0;  // the level is not there at once
            b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
            b.seconds(1);
            set_level(b, 1, 30);
            b.seconds(3);
            const std::string l = b.reply("beastmaster.list");
            CAPTURE(l);
            for (const char* n : {"Fang", "Tusk", "Rex", "Moss"})
                CHECK(says(l, std::string(n) + " - wolf, loyalty 1, out"));
            CHECK_FALSE(b.noted("home"));
            b.spawnable(4);
        }
    }
}

TEST_CASE("beastmaster: when five beasts go home at once their player can read it of each") {
    BeastRig b({{"notes_at", "box"}, {"home_beasts", "0"}});
    set_level(b, 1, 5);  // one place
    std::string data;
    for (const char* n : {"Fang", "Tusk", "Rex", "Moss", "Bruno", "Ash"}) data += "b " + kMine + " wolf 0 1 " + n + "\n";
    write(b.data, data);
    b.spawnable(1);
    b.r.fake.session = 2;
    fire_load(1);
    std::string read;
    for (int i = 0; i < 30; ++i) {
        b.seconds(1);
        read += box(b) + "\n";
    }
    for (const char* n : {"Tusk", "Rex", "Moss", "Bruno", "Ash"}) CHECK(says(read, std::string(n) + " goes home: 1 active slot."));
    CHECK_FALSE(says(read, "Fang goes home"));
}

TEST_CASE("words: the guide, a card's texts, talents and titles come in the game's language, and what is typed may be in it") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}, {"natures", "1"}, {"happiness", "1"}, {"armour", "1"}});
    std::filesystem::create_directories(std::filesystem::path(b.folder) / "languages");
    write(b.folder + L"\\languages\\de.txt",
          "en: Tame\nto: Zähmen\nen: Hold {key} and choose Tame.\nto: Halte {key} und nimm Zähmen.\n"
          "en: Strength\nto: Kraft\nen: +{n} % damage a point\nto: +{n} % Schaden je Punkt\n"
          "en: {n} point\nen: {n} points\none: {n} Punkt\nmany: {n} Punkte\nen: {points} ({n} left)\nto: {points} ({n} übrig)\n"
          "en: {name} {title}\nto: {name} {title}\nen: the Mighty\nto: der Mächtige\n"
          "en: Fierce\nto: Wild\nen: damage\nto: Schaden\nen: health\nto: Leben\nen: {nature}: +{n} % {up}, -{n} % {down}\nto: {nature}: +{n} % {up}, -{n} % {down}\n"
          "en: None\nto: Keine\nen: Armour: {armour}\nto: Rüstung: {armour}\n");
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");  // a language file is read once a load
    write(b.data, "b " + kMine + " wolf 0 0 Fang\ny " + kMine + " 450 Fang\nn " + kMine + " fierce - 0 Fang\ndd " + kMine + " 1 mighty foes:500 Fang\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    const std::string guide = b.reply("beastmaster.guide zä");
    CHECK_MESSAGE(says(guide, "Zähmen:\n"), guide);
    CHECK(says(guide, "Halte F3 und nimm Zähmen."));
    CHECK(says(guide, "Beat a wild beast below 25 % health"));  // not translated: English
    CHECK(says(b.reply("beastmaster.guide tame"), "Zähmen:\n"));  // the English word still finds it
    const std::string talents = b.reply("beastmaster.talents Fang");
    CHECK_MESSAGE(says(talents, "Kraft 0/5: +4 % Schaden je Punkt"), talents);
    CHECK(says(talents, " Punkte ("));
    CHECK(says(talents, "Wild: +10 % Schaden, -10 % Leben"));
    CHECK(says(talents, "Rüstung: Keine"));
    CHECK(says(b.reply("beastmaster.list"), "1. Fang der Mächtige - wolf"));
    CHECK(says(b.reply("beastmaster.title Fang der Mächtige"), "Fang der Mächtige"));
    at_stable(b);
    CHECK(says(b.reply("beastmaster.talent Fang kraft"), "Fang: Kraft 1/5"));
    CHECK(says(b.reply("beastmaster.talent Fang strength"), "Fang: Kraft 2/5"));
    CHECK(says(b.reply("beastmaster.talents Fang", 2, 0xBB), "Strength") == false);  // not theirs
    CHECK(b.host->status(b.id) == "running");
}

// ---- 1.37.0: texts only some situations say, each said once (what tools/beastmaster_said.py compares is what tests say) ----
namespace {
std::string tips_of(const Fake::Win& w) {
    std::string all;
    for (const auto& t : w.tips) all += t + "\n";
    return all;
}
}  // namespace

TEST_CASE("texts: treats and armour: worn in part, whole, switched off, a word that is no armour") {
    CareRig b;
    b.wolf();
    CHECK(b.reply("beastmaster.armour wood Wolf") == "Armour is hide, bone or metal.");
    b.reply("beastmaster.armour bone Wolf");
    b.paid(kBones, 20);
    at_stable(b);
    press(b, kE);
    click(b, "tab.stable");
    click(b, "beast.Wolf");
    click(b, "tab.beast");
    CHECK(says(tips_of(shown(b)), "Its armour is whole"));
    b.hit(10);
    CHECK(says(b.reply("beastmaster.talents Wolf"), "Armour: Bone, 60 % left"));
    CareRig off({{"happiness", "0"}, {"armour", "0"}});
    off.wolf();
    CHECK(off.reply("beastmaster.armour hide Wolf") == "Armour is off (the setting Beasts can wear armour).");
}

TEST_CASE("texts: one find, one slot, one point too many, one minute and one hour") {
    BeastRig b;
    find_items(b);
    set_daytime(b.r.fake, 12.0);
    home_save(b, "b " + kMine + " wolf 0 0 Fang\n");
    large_stable(b, 950, 10, 0, 0);
    homes_ready(b, 1);
    b.seconds(32);
    next_dawn(b);
    CHECK(noted(b, "One of your beasts at home found something: pet a beast of yours at the Large Stable to get it."));

    BeastRig g({{"slot2_level", "0"}, {"slot3_level", "0"}, {"slot4_level", "0"}, {"rest_s", "0"}});
    CHECK(says(g.reply("beastmaster.guide call"), "You have one active slot."));
    CHECK(says(g.reply("beastmaster.guide call"), "A beast that falls is never lost."));

    BeastRig t;
    t.reply("beastmaster.give wolf");
    t.reply("beastmaster.loyalty Wolf 3");
    at_stable(t);
    for (int i = 0; i < 2; ++i) t.reply("beastmaster.talent Wolf strength");
    t.reply("beastmaster.loyalty Wolf 2");
    CHECK(t.reply("beastmaster.talent Wolf guard") == "Wolf has 1 talent point spent too many: reset to choose again.");

    GoalRig m("", {{"happiness", "1"}, {"milestone_treat_min", "1"}, {"milestone_rest_h", "1"}});
    CHECK(says(m.page(), "Reward: a treat's happy time is 1 min longer."));
    CHECK(says(m.page(), "Reward: parents rest 1 game hour less from pairing."));
}

TEST_CASE("texts: a place at home for one that is training, and without a place or an account") {
    BeastRig b;
    in_base(b);
    place(b.r.fake, 1, 5, 10, 5);
    b.seconds(1);
    write(b.data, "b " + kMine + " wolf 0 0 Fang\ng " + kMine + " 0.1000 300.0,10.0,0.0 Fang\nq 300.0 10.0 0.0 -\ns 1\n");
    b.r.fake.session = 3;
    fire_load(1);
    flame_altar(b, 900, 0, 0);
    b.seconds(34);
    std::string s = b.reply("beastmaster.live Fang");
    CHECK_MESSAGE((says(s, "it comes when it leaves the Training Grounds") || says(s, "You look")), s);
    b.r.fake.components.erase({ecs::CurrentTransform::kHash, 1});
    CHECK(b.reply("beastmaster.live Fang") == "Your place is not known yet.");
}

TEST_CASE("texts: the card's tip of each pack tactic says who has it") {
    BeastRig b({{"tactics", "1"}, {"abilities", "1"}});
    write(b.data, "b " + kMine + " wolf 0 0 Wa\nb " + kMine + " boar 0 0 Bo\nb " + kMine + " sabretooth 0 0 Sa\nb " + kMine +
                      " bear 0 0 Be\nb " + kMine + " snake 0 0 Sn\na " + kMine + " Wa\ns 1\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    at_stable(b);
    press(b, kE);
    std::string all;
    for (const char* n : {"Wa", "Bo", "Sa", "Be", "Sn"}) {
        click(b, "tab.stable");
        click(b, std::string("beast.") + n);
        click(b, "tab.beast");
        all += tips_of(shown(b));
    }
    CAPTURE(all);
    CHECK(says(all, "Wolves, hounds, foxes, hyenas and jackals, out together near you: "));
    CHECK(says(all, "Boars and aurochs, out together near you: "));
    CHECK(says(all, "Sabretooths, panthers, lynxes and lions, out together near you: "));
    CHECK(says(all, "Bears, out together near you: "));
    CHECK(says(all, "Snakes and rats, out together near you: "));
    CHECK(says(all, "A boar, aurochs or bear, and any other fighter, out together near you: "));
}

TEST_CASE("texts: the ride tip of a player who joined names the wheel, not the host's key") {
    RideRig c({{"tips", "1"}});
    set_level(c, 2, 10);
    c.reply("beastmaster.as #2 give wolf");
    c.reply("beastmaster.as #2 loyalty Wolf 3");
    next_beast(c, 1234);
    c.reply("beastmaster.as #2 call Wolf");
    component<ecs::DynamicEnemy01BehaviorState>(c.r.fake, 1234).guardEntityId.id = 2;
    const auto at = component<ecs::CurrentTransform>(c.r.fake, 2);
    component<ecs::CurrentTransform>(c.r.fake, 1234) = at;
    c.seconds(70);
    bool told = false;
    for (const auto& [player, text] : c.r.fake.tells)
        told |= player == 2 && says(text, "Wolf lets you ride it now: stand beside it and choose Ride on the beast wheel.");
    CHECK(told);
}

TEST_CASE("texts: the news name finds of several beasts, and a young one that waits for a place") {
    BeastRig b;
    std::string text = "s 1\nd 300.0 10.0 0.0 -\ne " + kMine + " 0.00 300.0,10.0,0.0 3 Rex Luna\n";
    for (const char* n : {"Rex", "Luna", "C", "D", "E", "F", "G", "H", "I", "J"}) text += "b " + kMine + " wolf 0 0 " + n + "\n";
    write(b.data, text + "o " + kMine + " 2 C\no " + kMine + " 1 D\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(2);
    const std::string s = b.reply("beastmaster.news");
    CAPTURE(s);
    CHECK(says(s, "2 of your beasts have finds for you at the Large Stable"));
    CHECK(says(s, "the young one of Rex and Luna waits for a free place"));
}

TEST_CASE("texts: the whistle for two beasts, for two that keep their spots, and for one that rests") {
    BeastRig b({{"call_cooldown_s", "0"}});
    set_level(b, 1, 30);
    wolf_at(b, 0, 4);
    b.reply("beastmaster.give boar");
    out_at(b, "Boar", 1235, 0, 6);
    b.seconds(3);
    CHECK(b.reply("beastmaster.whistle") == "You whistle: Wolf, Boar come to you.");
    b.seconds(3);
    REQUIRE(says(b.reply("beastmaster.stay Wolf"), "stays here"));
    REQUIRE(says(b.reply("beastmaster.stay Boar"), "stays here"));
    CHECK(b.reply("beastmaster.whistle") == "Wolf, Boar keep their spots (Stay or Guard): tell them to Follow first.");
    b.reply("beastmaster.give hound");
    out_at(b, "Hound", 1236, 0, 5);
    b.seconds(3);
    CHECK(b.reply("beastmaster.whistle") == "You whistle: Hound comes to you. Wolf, Boar keep their spots (Stay or Guard).");
    BeastRig r({{"back_after_rest", "1"}});
    wolf_at(r, 0, 4);
    deliver(r.r.fake, "EntityDiedEvent", died_event(1234));
    r.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    r.seconds(2);
    CHECK(r.reply("beastmaster.whistle") == "Your beasts out cannot come now: they rest.");
}

// Its message is told at the next check, up to a second after the fall.
TEST_CASE("fell: a script reload in the second after a beast fell does not lose the message") {
    BeastRig b;
    b.reply("beastmaster.give wolf");
    b.spawnable(3);
    REQUIRE(says(b.reply("beastmaster.call Wolf"), "comes"));
    b.seconds(3);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    CHECK(says(b.saved(), "\nx " + kMine + " Wolf fell; it comes back in "));
    SUBCASE("a reload") {
        b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
        b.seconds(20);
        CHECK(noted(b, "While you were away: Wolf fell; it comes back in 1:00."));
    }
    SUBCASE("no reload: told once, and nothing is left in the save") {
        b.seconds(20);
        CHECK(noted(b, "Wolf fell; it comes back in 0:5"));
        CHECK_FALSE(noted(b, "While you were away"));
    }
    CHECK_FALSE(says(b.saved(), "\nx "));
    int told = 0;
    for (const auto& n : b.r.fake.notes) told += says(n, "Wolf fell");
    CHECK(told == 1);
}

TEST_CASE("translated: kinds, food, the wheel, the beast line and the orders come in the game's language") {
    BeastRig b({{"call_cooldown_s", "0"}, {"call_mana_pct", "0"}});  // the fake's game is German
    std::filesystem::create_directories(std::filesystem::path(b.folder) / "languages");
    write(b.folder + L"\\languages\\de.txt",
          "en: Wolf\nto: Wolf\nen: Boar\nto: Keiler\nen: a {kind}\nto: ein {kind}\nen: Lean Meat\nto: Mageres Fleisch\n"
          "en: {name}: can be tamed. Beat it below {pct} % health and Tame it, or Feed it {item} ({n} times).\n"
          "to: {name}: zähmbar, unter {pct} % Leben oder mit {n} x {item}.\n"
          "en: {name} - {kind}, loyalty {n}, {state}\nto: {kind} {name}, Treue {n}, {state}\nen: at home\nto: zu Hause\n"
          "en: Beasts ({mode}):\nto: Tiere ({mode}):\nen: defending\nto: verteidigen\nen: out\nto: draußen\n"
          "en: Call {name}\nto: Rufe {name}\nen: Attack\nto: Angriff\nen: Beasts\nto: Tiere\nen: Stay\nto: Bleib\n"
          "en: {name} stays here. Follow on the wheel (or /beastmaster follow) brings it along again.\nto: {name} bleibt hier.\n"
          "en: {name} the {kind} comes.\nto: {kind} {name} kommt.\nen: No such beast (/beastmaster list shows yours).\nto: Kein solches Tier.\n"
          "en: {name} follows you again.\nto: {who} folgt dir wieder.\n");
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");  // a language file is read once a load
    REQUIRE(b.host->status(b.id) == "running");
    b.reply("beastmaster.give boar");
    CHECK(says(b.reply("beastmaster.list"), "1. Keiler Boar, Treue 1, zu Hause"));
    CHECK(says(b.reply("beastmaster.list", 2, 0xBB), "You have no beasts yet"));  // the joined player's game has not said
    CHECK(b.reply("beastmaster.call Rex") == "Kein solches Tier.");
    b.r.fake.wheels.clear();
    press(b, VK_F3);
    REQUIRE(b.r.fake.wheels.size() == 1);
    CHECK(index_of(b.r.fake.wheels[0].items, "Rufe Boar (Keiler)") >= 0);
    CHECK(index_of(b.r.fake.wheels[0].items, "Angriff") >= 0);
    next_beast(b, 1234);
    b.reply("beastmaster.call Boar");
    component<ecs::DynamicEnemy01BehaviorState>(b.r.fake, 1234).guardEntityId.id = 1;
    place(b.r.fake, 1234, 0, 10, 5);
    b.seconds(2);
    CHECK(b.hud("out") == "Tiere (verteidigen): Boar (draußen)");
    CHECK(b.reply("beastmaster.stay Boar") == "Boar bleibt hier.");
    CHECK(b.reply("beastmaster.follow Boar") == "Boar follows you again.");  // {who} is no place of the English text: English
    CHECK(b.host->status(b.id) == "running");
}

// ---- 1.37.0: each player who joined reads their own game's language ----
namespace {
const std::string kGerman =
    "en: No such beast (/beastmaster list shows yours).\nto: Kein solches Tier.\nen: Beasts ({mode}):\nto: Tiere ({mode}):\n"
    "en: Beasts\nto: Tiere\nen: Attack\nto: Angriff\nen: at home\nto: zu Hause\n";
const std::string kFrench =
    "en: No such beast (/beastmaster list shows yours).\nto: Aucune bête de ce nom.\nen: Beasts ({mode}):\nto: Bêtes ({mode}) :\n"
    "en: Beasts\nto: Bêtes\nen: Attack\nto: Attaque\nen: at home\nto: au repos\nen: Boar\nto: Sanglier\n"
    "en: rests {time}\nto: dort encore {time} min\n"
    "en: You tamed {kind}: {name}\nto: {name} : {kind} !\n";
// languages/<code>.txt for each, and the script loads anew with them.
void languages(BeastRig& b, const std::map<std::string, std::string>& files) {
    const auto dir = std::filesystem::path(b.folder) / "languages";
    std::filesystem::create_directories(dir);
    for (const auto& [code, text] : files) write((dir / (code + ".txt")).wstring(), text);
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
}
void speaks(BeastRig& b, uint32_t p, uint64_t account, const std::string& code) {
    from_player(b, p, account, "{\"t\":\"lang\",\"code\":\"" + code + "\"}");
}
std::string no_beast(BeastRig& b, uint32_t p, uint64_t account) { return b.reply("beastmaster.call Rex", p, account); }
const std::string kNoBeast = "No such beast (/beastmaster list shows yours).";
}  // namespace

TEST_CASE("lang: two players in two languages at once: answers, window, wheel and beast line; one without a file or a word stays English") {
    BeastRig b({{"stable_markers", "1"}}, true);  // the host's game is German
    languages(b, {{"de", kGerman}, {"fr", kFrench}});
    add_player(b.r.fake, 3, 0xCC, 28, 10, 0);
    add_entity(b.r.fake, 3);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    CHECK(no_beast(b, 2, 0xBB) == kNoBeast);  // not said yet
    speaks(b, 2, 0xBB, "fr_fr");
    speaks(b, 3, 0xCC, "pl_pl");              // no such file
    CHECK(no_beast(b, 1, 0xAA) == "Kein solches Tier.");
    CHECK(no_beast(b, 2, 0xBB) == "Aucune bête de ce nom.");
    CHECK(no_beast(b, 3, 0xCC) == kNoBeast);
    CHECK(says(b.reply("beastmaster.list"), "1. Fang - wolf, loyalty 1, zu Hause"));
    const std::string list = b.reply("beastmaster.list", 2, 0xBB);
    CHECK_MESSAGE(says(list, "Tusk - Sanglier, loyalty 1, au repos"), list);  // the names they gave stay
    CHECK(sent_to(b, 2).empty());  // no answer to the message
    from_player(b, 2, 0xBB, R"({"t":"wheel"})");
    from_player(b, 3, 0xCC, R"({"t":"wheel"})");
    REQUIRE(sent_to(b, 2).size() == 1u);
    CHECK(has_part(sent_to(b, 2), "\"Attaque\""));
    CHECK(has_part(sent_to(b, 3), "\"Inspect\""));
    take_sent(b, 2);
    b.reply("beastmaster.as #2 open Tusk");
    CHECK(has_part(sent_to(b, 2), "\"title\":\"Bêtes\"", "Sanglier"));
    take_sent(b, 2);
    speaks(b, 2, 0xBB, "en_us");  // too soon after the last: at most one every 2 s
    CHECK(no_beast(b, 2, 0xBB) == "Aucune bête de ce nom.");
    b.seconds(5);
    speaks(b, 2, 0xBB, "en_us");  // changed in the game's settings: the open window follows
    b.seconds(2);
    CHECK(no_beast(b, 2, 0xBB) == kNoBeast);
    CHECK(has_part(sent_to(b, 2), "\"title\":\"Beasts\"", "boar"));
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("lang: the beast line and a message of a joined player come in their language, the host's in the host's") {
    BeastRig b({}, true);
    languages(b, {{"de", kGerman}, {"fr", kFrench}});
    b.r.fake.net_peer_version = 1;
    speaks(b, 2, 0xBB, "fr_fr");
    b.spawnable(4);
    tame_for_player2(b);
    b.seconds(2);
    CHECK(has_part(sent_to(b, 2), "\"t\":\"note\"", "Wolf : a wolf !"));
    CHECK(has_part(sent_to(b, 2), "\"t\":\"line\"", "Bêtes (defending) : "));
    CHECK_FALSE(has_part(sent_to(b, 2), "You tamed"));
}

TEST_CASE("lang: a player who leaves and comes back keeps their language until their game says another") {
    BeastRig b({}, true);
    languages(b, {{"de", kGerman}, {"fr", kFrench}});
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    speaks(b, 2, 0xBB, "fr_fr");
    remove_entity(b.r.fake, 2);
    b.seconds(3);
    add_player(b.r.fake, 4, 0xBB, 30, 10, 0);  // another entity, the same account
    add_entity(b.r.fake, 4);
    b.seconds(2);
    CHECK(no_beast(b, 4, 0xBB) == "Aucune bête de ce nom.");
    speaks(b, 4, 0xBB, "de_de");
    CHECK(no_beast(b, 4, 0xBB) == "Kein solches Tier.");
    b.r.fake.session = 3;  // another world
    fire_load(1);
    b.seconds(1);
    speaks(b, 4, 0xBB, "fr_fr");
    CHECK(no_beast(b, 4, 0xBB) == "Aucune bête de ce nom.");
}

TEST_CASE("lang: only a language the game has is taken; anything else is dropped with one log line, and nobody changes another's") {
    BeastRig b({}, true);
    languages(b, {{"fr", kFrench}, {"xx", kFrench}});
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    for (const char* bad : {R"("../fr")", R"("xx_xx")", R"("FR_fr")", R"("fr")", R"("fr_fr\u0000")", "7", "true", "null", R"(["fr_fr"])",
                            R"({"fr_fr":1})", R"("")"})
        from_player(b, 2, 0xBB, std::string(R"({"t":"lang","code":)") + bad + "}");
    from_player(b, 2, 0xBB, R"({"t":"lang"})");
    from_player(b, 2, 0xBB, R"({"t":"lang","code":")" + std::string(9000, 'f') + "\"}");
    CHECK(no_beast(b, 2, 0xBB) == kNoBeast);
    CHECK(log_count(b, "bad fields in a lang") == 1u);
    speaks(b, 2, 0xAA, "fr_fr");  // player 2 with player 1's account
    CHECK(says(no_beast(b, 1, 0xAA), "No such beast"));
    for (int i = 0; i < 2000; ++i) speaks(b, 2, 0xBB, i % 2 ? "fr_fr" : "de_de");  // the first counts, no more within 2 s
    CHECK(no_beast(b, 2, 0xBB) == kNoBeast);  // de_de: no file
    CHECK(sent_to(b, 2).empty());
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("lang: a joined player's game tells the server its language, again each minute, when it changes and in another session") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 0;
    client_steps(b, 181 + 60);
    CHECK(lang_up(b).empty());  // no Beastmaster answers
    b.r.fake.net_peer_version = 1;
    b.r.fake.language = "";     // the game's text is not known yet
    client_steps(b, 60);
    CHECK(lang_up(b).empty());
    b.r.fake.language = "fr_fr";
    client_steps(b, 6 * 60);
    REQUIRE(lang_up(b).size() == 1u);
    CHECK(says(lang_up(b)[0], "\"code\":\"fr_fr\""));
    client_steps(b, 48 * 60);
    CHECK(lang_up(b).size() == 1u);
    client_steps(b, 12 * 60);  // said again each minute: the server may have loaded Beastmaster anew, or dropped it
    REQUIRE(lang_up(b).size() == 2u);
    CHECK(says(lang_up(b)[1], "\"code\":\"fr_fr\""));
    b.r.fake.language = "pl_pl";
    client_steps(b, 6 * 60);
    REQUIRE(lang_up(b).size() == 3u);
    CHECK(says(lang_up(b)[2], "\"code\":\"pl_pl\""));
    b.r.fake.net_peer_version = 0;  // left; another server
    client_steps(b, 60);
    b.r.fake.tick -= 3000;
    b.r.fake.net_peer_version = 1;
    client_steps(b, 60);
    CHECK(lang_up(b).size() == 4u);
}

TEST_CASE("lang: a translated window counts its rests down on the joined player's game too; the server does not send it each second") {
    BeastRig b({}, true);
    languages(b, {{"fr", kFrench}});
    joined_resting_at_stable(b);
    take_sent(b, 2);
    speaks(b, 2, 0xBB, "fr_fr");
    b.reply("beastmaster.as #2 open");
    const auto rest = [](const Fake::Win& w) {
        int m = 0, s = 0;
        for (const auto& t : w.texts) {
            const size_t at = t.find("encore ");
            if (at != std::string::npos && std::sscanf(t.c_str() + at, "encore %d:%d", &m, &s) == 2) return m * 60 + s;
        }
        return -1;
    };
    relay_down(b, 2);
    REQUIRE(b.r.fake.windows.size() == 1u);
    const int first = rest(b.r.fake.windows.back());
    REQUIRE(first > 60);
    b.seconds(5);
    CHECK(wins(sent_to(b, 2)).empty());
    client_steps(b, 181 + 60);
    REQUIRE(!b.r.fake.window_updates.empty());
    CHECK(first - rest(b.r.fake.window_updates.back()) == 9);
    // what a server says about it can be anything
    for (const char* bad : {"7", "[7]", "[[1,2]]", R"([["",""]])", R"([[" "," "]])", R"([["%d+(","["]])", R"({"a":1})"})
        from_server(b, std::string(R"({"t":"win","n":1,"rows":[{"text":"a 1:20 b"}],"counts":)") + bad + "}");
    client_steps(b, 120);
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("lang: a language file with texts far too long for the game's boxes stops nothing") {
    BeastRig b({{"stable_markers", "1"}, {"natures", "1"}, {"armour", "1"}}, true);
    std::string file;
    std::istringstream in(slurp((std::filesystem::path(EMF_SOURCE_DIR) / "mods" / "beastmaster" / "languages" / "template.txt").wstring()));
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("en: ", 0) != 0) continue;
        const std::string text = line.substr(4);
        std::string more = text;
        for (int i = 0; i < 40; ++i) more += " ß" + text.substr(0, 1) + "öööööööö";
        file += "en: " + text + "\nto: " + more + "\n";
    }
    REQUIRE(file.size() > 100000u);
    languages(b, {{"de", file}});
    b.r.fake.net_peer_version = 1;
    joined_at_stable(b);
    speaks(b, 2, 0xBB, "de_de");
    b.reply("beastmaster.as #2 open Tusk");
    for (const char* word : {"list", "guide", "journal", "talents Grey", "inspect", "call Grey", "stay", "whistle", "trial"})
        b.reply(std::string("beastmaster.") + word, 2, 0xBB);
    from_player(b, 2, 0xBB, R"({"t":"wheel","rings":true})");
    from_player(b, 2, 0xBB, R"({"t":"orders"})");
    b.r.fake.wheels.clear();
    press(b, VK_F3);
    b.reply("beastmaster.call Fang");
    b.seconds(35);
    relay_down(b, 2);
    client_steps(b, 240);
    CHECK_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK(b.r.fake.wheels.size() == 1u);
}

TEST_CASE("lang: a reload of the script on the server: the language comes back from the save, or the next time their game says it") {
    BeastRig b({}, true);
    languages(b, {{"fr", kFrench}});
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    speaks(b, 2, 0xBB, "fr_fr");
    b.seconds(3);
    CHECK_MESSAGE(says(b.saved(), "lg 0x00000000000000bb fr_fr"), b.saved());
    b.edit_main("-- reloaded\n", "-- reloaded again\n");
    b.seconds(1);
    CHECK(no_beast(b, 2, 0xBB) == "Aucune b\xC3\xAAte de ce nom.");
    add_player(b.r.fake, 3, 0xCC, 28, 10, 0);  // no beasts, so nothing of theirs is kept
    add_entity(b.r.fake, 3);
    speaks(b, 3, 0xCC, "fr_fr");
    b.seconds(70);
    CHECK_FALSE(says(b.saved(), "00cc fr_fr"));
    b.edit_main("-- reloaded again\n", "-- and again\n");
    b.seconds(1);
    CHECK(no_beast(b, 3, 0xCC) == kNoBeast);
    speaks(b, 3, 0xCC, "fr_fr");
    CHECK(no_beast(b, 3, 0xCC) == "Aucune b\xC3\xAAte de ce nom.");
}

TEST_CASE("lang: what happens to a player's beasts after a restart of the server, before they are back, is written in their language") {
    BeastRig b({}, true);
    languages(b, {{"fr", kFrench + "en: {name}'s Training Grounds is gone: it went back to the stable.\nto: Plus de terrain : {name} est au repos.\n"}});
    remove_entity(b.r.fake, 2);
    write(b.data, "b 0x00000000000000bb wolf 0 0 Lone\ng 0x00000000000000bb 0.5000 10.0,10.0,0.0 Lone\nq 10.0 10.0 0.0 -\ns 1\n"
                  "lg 0x00000000000000bb fr_fr\nlg 0x00000000000000aa ../../x\nlg 0x00000000000000cc\nlg\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(85);
    REQUIRE_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    CHECK_MESSAGE(says(b.saved(), "x 0x00000000000000bb Plus de terrain : Lone est au repos."), b.saved());
    CHECK(says(b.saved(), "lg 0x00000000000000bb fr_fr"));
    CHECK_FALSE(says(b.saved(), "../x"));
}

TEST_CASE("lang: a game that changes its language again and again has the save written once a minute at most") {
    BeastRig b({}, true);
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    b.seconds(3);
    StepCount count(*b.host, b.id);
    for (int i = 0; i < 60; ++i) {
        speaks(b, 2, 0xBB, i % 2 ? "fr_fr" : "de_de");
        b.seconds(3);
    }
    count.end_step();
    uint64_t n = 0;
    for (const auto& [what, times] : count.by_call)
        if (what.find("emf.save_world_data") != std::string::npos) n += times;
    CHECK(n >= 1);
    CHECK(n <= 4);
}

TEST_CASE("lang: a talent whose translated name has three words can be typed") {
    BeastRig b;
    languages(b, {{"de", "en: Second Wind\nto: Zweiter langer Atem\nen: Strength\nto: Die ganz gro\xC3\x9F" "e Kraft\n"}});
    b.reply("beastmaster.give wolf");
    const std::string none = b.reply("beastmaster.talent Wolf nonsense");
    CHECK(says(none, "A talent is"));
    for (const char* typed : {"Wolf Zweiter langer Atem", "Wolf zweiter LANGER atem", "Wolf second wind", "Wolf second_wind", "Wolf Strength",
                              "1 Die ganz gro\xC3\x9F" "e Kraft"}) {
        const std::string said = b.reply(std::string("beastmaster.talent ") + typed);
        CHECK_FALSE_MESSAGE(says(said, "A talent is"), said);
        CHECK_FALSE_MESSAGE(says(said, "No such beast"), said);
    }
    CHECK(says(b.reply("beastmaster.talent Zweiter langer Atem"), "A talent is"));  // no beast named
}

TEST_CASE("lang: the card's talents in the game's look do not say Talents twice, whatever stands behind the word in a language") {
    LookRig b(true);
    b.edit_main("LOOK = { n = 0, shown = true }\n",
                "emf.command(\"trail\", \"test\", function() for _, r in ipairs(LOOK.def.detail) do if r.separator and r.trailing then "
                "emf.reply(r.trailing) end end end)\n");
    languages(b, {{"fr", "en: Talents: {talents}\nto: Dons\xEF\xBC\x9A{talents}\nen: Talents\nto: Dons\n"}, {"de", ""}});
    b.r.fake.net_peer_version = 1;
    from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    speaks(b, 2, 0xBB, "fr_fr");
    joined_at_stable(b);
    relay_down(b, 2);
    b.look("ev click beast.Tusk");
    relay_up(b, 2, 0xBB);
    relay_down(b, 2);
    const std::string trail = b.reply("beastmaster.trail");
    CHECK_FALSE(trail.empty());
    CHECK_FALSE_MESSAGE(says(trail, "Dons"), trail);
    // an older server sends the whole line only
    from_server(b, R"({"t":"win","n":9,"title":"Beasts","rows":[],"model":{"title":"Beasts","rows":[],"actions":[],"card":{"name":"x","lines":[],"talents":[],"talents_head":"Talents: none, 1 point left"}}})");
    CHECK(b.host->status(b.id) == "running");
}

TEST_CASE("lang: a wheel with rings opens on a joined player's game however long a label is, and a pick of it counts") {
    BeastRig b({}, true);
    std::string longer = "\xD0\x96";
    for (int i = 0; i < 80; ++i) longer += "\xD0\xB6";
    languages(b, {{"fr", "en: Attack\nto: " + longer + "\nen: Tame\nto: x" + longer + "\nen: Inspect\nto: xy" + longer + "\n"}});
    b.r.fake.net_peer_version = 1;
    joined_beasts(b);
    speaks(b, 2, 0xBB, "fr_fr");
    from_player(b, 2, 0xBB, R"({"t":"wheel","rings":true})");
    REQUIRE(sent_to(b, 2).size() == 1u);
    const std::string sent = sent_to(b, 2)[0];
    CHECK(says(sent, "\"tree\":"));
    size_t cut = 0;
    std::string attack;
    for (size_t at = sent.find('"'); at != std::string::npos;) {
        const size_t end = sent.find('"', at + 1);
        if (end == std::string::npos) break;
        const std::string text = sent.substr(at + 1, end - at - 1);
        CHECK_MESSAGE(text.size() <= 96u, text);
        if (text.size() > 60 && text.substr(text.size() - 2) == "..") {
            ++cut;
            CHECK((static_cast<unsigned char>(text[text.size() - 3]) & 0xC0) == 0x80);  // a whole letter before the dots
            if (text[0] != 'x') attack = text;
        }
        at = sent.find('"', end + 1);
    }
    CHECK(cut == 3);
    // the pick comes back with the label as it was sent
    const std::string tree = sent.substr(sent.find("\"tree\":"));
    REQUIRE(!attack.empty());
    take_sent(b, 2);
    b.r.fake.tells.clear();
    from_player(b, 2, 0xBB, R"({"t":"pick","seq":1,"path":"2","label":")" + attack + "\"}");
    CHECK_MESSAGE(b.r.fake.tells.size() + sent_to(b, 2).size() >= 1u, tree);
}

namespace {
// Each English text of the mod in Cyrillic, `longer_pct` longer (two bytes a letter: with 40 %, 2.8 times the bytes); the {places} stay.
std::string cyrillic_file(int longer_pct) {
    std::string file;
    std::istringstream in(slurp((std::filesystem::path(EMF_SOURCE_DIR) / "mods" / "beastmaster" / "languages" / "template.txt").wstring()));
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("en: ", 0) != 0) continue;
        const std::string text = line.substr(4);
        std::string to;
        bool place = false;
        int letters = 0;
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '{') place = true;
            const bool n = text[i] == '\\' && i + 1 < text.size();
            if (n) to += text[i], ++i, to += text[i];
            else if (!place && std::isalpha(static_cast<unsigned char>(text[i]))) to += "\xD0\xB6", ++letters;
            else to += text[i];
            if (text[i] == '}') place = false;
        }
        for (int i = 0; i < letters * longer_pct / 100; ++i) to += "\xD0\xB6";
        file += "en: " + text + "\nto: " + to + "\n";
    }
    return file;
}
}  // namespace

TEST_CASE("lang: the Beasts window of a joined player with 16 beasts fits one message in Cyrillic too, in the game's look and without") {
    bool look = false;
    int longer = 40;
    SUBCASE("the plain window") {}
    SUBCASE("in the game's look") { look = true; }
    SUBCASE("the plain window, texts twice as long") { longer = 100; }
    SUBCASE("in the game's look, texts twice as long") { look = true, longer = 100; }
    BeastRig b({{"breeding", "1"}, {"natures", "1"}, {"happiness", "1"}, {"armour", "1"}, {"abilities", "1"}, {"tactics", "1"},
                {"collection_max", "16"}, {"milestone_places", "0"}}, true);
    languages(b, {{"ru", cyrillic_file(longer)}});
    b.r.fake.net_peer_version = 1;
    with_offers(b.r.api);
    std::string data = "b 0x00000000000000aa wolf 0 0 Fang\na 0x00000000000000aa Fang\n";
    const std::string bb = " 0x00000000000000bb ";
    for (int i = 0; i < 16; ++i) {
        const std::string name = "\xD0\x96\xD0\xB6\xD0\xB6\xD0\xB6\xD0\xB6\xD0\xB6\xD0\xB6 " + std::to_string(1000 + i);
        data += "b" + bb + (i % 2 ? "white_wolf" : "stormcrest") + " 0 0 " + name + "\ny" + bb + "100 " + name + "\nn" + bb +
                (i % 2 ? "stubborn quick_learner,timid 0 " : "skittish night_eyed,glutton 0 ") + name + "\nh" + bb + "1700 1 50 " + name + "\n";
        if (i < 4) data += "a" + bb + name + "\n";
    }
    write(b.data, data + "s 1\n");
    set_level(b, 2, 30);
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
    if (look) from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
    speaks(b, 2, 0xBB, "ru_ru");
    at_stable(b);
    den(b, 970, 10, 0);
    b.seconds(32);
    const Fake::Off o = *last_offer(b, 960);
    take_sent(b, 2);
    o.cb(kServer, 2, 960, o.user);
    const auto first = wins(sent_to(b, 2));
    REQUIRE(first.size() == 1u);
    const std::string n = std::to_string(std::atoi(first[0].c_str() + first[0].find("\"n\":") + 4));
    for (const char* key : {"", "tab.journal", "tab.guide", "tab.stable", "beast.\xD0\x96\xD0\xB6\xD0\xB6\xD0\xB6\xD0\xB6\xD0\xB6\xD0\xB6 1005", "tab.beast", "pair"}) {
        if (*key) {
            take_sent(b, 2);
            from_player(b, 2, 0xBB, "{\"t\":\"click\",\"n\":" + n + ",\"key\":\"" + key + "\"}");
        }
        const auto sent = wins(sent_to(b, 2));
        const size_t bytes = sent.empty() ? 0 : sent.back().size();
        CHECK_MESSAGE(bytes > 0, key);
        CHECK_MESSAGE(bytes <= 16384, key);
        // shortened, but with its buttons: every partner on the pairing list, the talents else
        if (std::string(key) == "pair") {
            size_t with = 0;
            for (size_t at = 0; !sent.empty() && (at = sent.back().find("\"pair.with.", at)) != std::string::npos; ++at) ++with;
            CHECK_MESSAGE(with >= 15, with);
        } else if (std::string(key).find("beast") != std::string::npos) {
            CHECK(sent.back().find("\"talent.guard\"") != std::string::npos);
        }
        const bool model = !sent.empty() && sent.back().find("\"model\":") != std::string::npos;
        CHECK_MESSAGE(model == look, std::string(key));
        CHECK_MESSAGE(b.host->status(b.id) == "running", b.host->status(b.id));
    }
    CHECK(log_count(b, "is over the channel's") == 0u);
}

// ---- 1.37.0: a beast sent at a creature goes at once (go_for.lua) ----
namespace {
constexpr uint8_t kSleepState = 25, kHitState = 19;
ecs::DynamicAggro& aggro_of(BeastRig& b, uint32_t id) { return live_of<ecs::DynamicAggro>(b, id); }
ecs::TargetInfo& slot_of(BeastRig& b, uint32_t id) { return live_of<ecs::SelectedTargets>(b, id).targets[0]; }
void in_state(BeastRig& b, uint32_t id, uint8_t s) { ai_of(b, id).state = static_cast<emf::gen::enemy01::State>(s); }
// The game's AI looks at a pick only when its count changed. True when it saw one: the count is noted then.
bool ai_looks(BeastRig& b, uint32_t id) {
    auto& ai = ai_of(b, id);
    const uint16_t count = slot_of(b, id).changeCounter;
    if (ai.targetCounter == count) return false;
    ai.targetCounter = count;
    return slot_of(b, id).targetEntityId.id != 0;
}
// The place of `foe` in the beast's list as the game picks from it, or null.
const ecs::AggroTarget* alarmed_at(BeastRig& b, uint32_t id, uint32_t foe) {
    for (const auto& t : aggro_of(b, id).targets)
        if (t.entityId.id == foe && t.state == ecs::AggroTargetState::Alarmed) return &t;
    return nullptr;
}
// A wolf out 3 m from its owner in the game's state `s`, a foe (70) 6 m ahead under the crosshair.
void wolf_and_foe(BeastRig& b, uint8_t s = kStrollState) {
    stroller_out(b);
    armed(b, 1234);
    strolls_from(b, 1234, 3);
    in_state(b, 1234, s);
    ai_of(b, 1234).targetCounter = slot_of(b, 1234).changeCounter = 65535;
    creature(b, 70, 0, 6, kSkeletonFoe);
    b.look(1, 0, 11, 0, 0);
}
}  // namespace

TEST_CASE("go for: Attack tells the game of the new pick at once, whatever the beast did") {
    for (const uint8_t s : {kStrollState, uint8_t{kIdleState}, kSleepState, uint8_t{kGuardState}}) {
        CAPTURE(int(s));
        BeastRig b(kNatures);
        wolf_and_foe(b, s);
        REQUIRE(b.reply("beastmaster.attack") == "Your beasts attack (1).");
        CHECK(ordered(b, 1234) == 70u);
        CHECK(slot_of(b, 1234).changeCounter == 0);  // after 65535
        CHECK(ai_looks(b, 1234));
        const auto* t = alarmed_at(b, 1234, 70);  // or the game drops the pick
        REQUIRE(t);
        CHECK(t->aggro == 12.0f);
    }
}

TEST_CASE("go for: told again every half second until the beast fights, then no more") {
    BeastRig b(kNatures);
    wolf_and_foe(b, kHitState);
    b.reply("beastmaster.attack");
    REQUIRE(ai_looks(b, 1234));  // nothing comes of it in this state
    a_tenth(b);
    CHECK_FALSE(ai_looks(b, 1234));
    b.seconds(1);
    CHECK(ai_looks(b, 1234));
    in_state(b, 1234, kCombatState);
    b.seconds(3);
    CHECK_FALSE(ai_looks(b, 1234));
    unpick(b, 1234);  // the game dropped it
    a_tenth(b);
    CHECK(ordered(b, 1234) == 70u);
    CHECK(ai_looks(b, 1234));
}

TEST_CASE("go for: another creature under Attack is a new pick, also in a fight") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    b.reply("beastmaster.attack");
    REQUIRE(ai_looks(b, 1234));
    in_state(b, 1234, kCombatState);
    creature(b, 71, 5, 0, kSkeletonFoe);
    b.look(1, 0, 11, 0, 90);
    b.reply("beastmaster.attack");
    CHECK(ordered(b, 1234) == 71u);
    CHECK(ai_looks(b, 1234));
}

TEST_CASE("go for: the foe takes a free place in the beast's list, else that of the least aggro") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    for (int i = 0; i < 6; ++i) {
        aggro_of(b, 1234).targets[i].entityId.id = 80 + i;
        aggro_of(b, 1234).targets[i].aggro = i == 4 ? 1.0f : 5.0f;
    }
    SUBCASE("free") { aggro_of(b, 1234).targets[2].entityId.id = 0; }
    SUBCASE("least") {}
    const bool free = aggro_of(b, 1234).targets[2].entityId.id == 0;
    b.reply("beastmaster.attack");
    CHECK(aggro_of(b, 1234).targets[free ? 2 : 4].entityId.id == 70u);
    CHECK(aggro_of(b, 1234).targets[free ? 4 : 2].entityId.id == (free ? 84u : 82u));
}

TEST_CASE("go for: the game keeps the pick while the order runs, and may change it when it ends") {
    BeastRig b(kNatures);
    component<ecs::SpawnTime>(b.r.fake, 1234).spawnTime.value = 5'000'000'000;
    wolf_and_foe(b);
    b.reply("beastmaster.attack");
    CHECK(aggro_of(b, 1234).nextAllowedTargetChangeTime.value > 5'000'000'000);
    SUBCASE("dead: off the list") {
        b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;
        b.seconds(1);
        CHECK_FALSE(alarmed_at(b, 1234, 70));
    }
    SUBCASE("20 s over: the beast may go on by itself") {
        b.seconds(21);
        CHECK(alarmed_at(b, 1234, 70));
    }
    CHECK(aggro_of(b, 1234).nextAllowedTargetChangeTime.value == 0);
    CHECK_FALSE(held(b, 1234));
    in_state(b, 1234, kIdleState);
    ai_looks(b, 1234);
    b.seconds(2);
    CHECK_FALSE(ai_looks(b, 1234));
}

TEST_CASE("go for: nothing is told of a creature farther than the beast's kind may fight") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    std::vector<uint8_t> t(ecs::Enemy01BehaviorState::kSize, 0);
    auto* v = reinterpret_cast<ecs::Enemy01BehaviorState*>(t.data());
    v->combatSetup.maxNonPlayerTargetDistance = 20;
    v->combatCommitmentSetup.maxCommitment = 8;
    b.r.fake.templates[{ecs::Enemy01BehaviorState::kHash, 1234}] = t;
    place(b.r.fake, 70, 0, 10, 30);
    b.reply("beastmaster.attack");
    CHECK_FALSE(ai_looks(b, 1234));
    place(b.r.fake, 70, 0, 10, 15);
    a_tenth(b);
    CHECK(ai_looks(b, 1234));
    REQUIRE(alarmed_at(b, 1234, 70));
    CHECK(alarmed_at(b, 1234, 70)->aggro == 8.0f);
}

TEST_CASE("go for: Stay keeps its spot; one on Guard goes at once for what comes near it") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    SUBCASE("stay") {
        b.reply("beastmaster.stay Wolf");
        ai_looks(b, 1234);
        b.reply("beastmaster.attack");
        b.seconds(2);
        CHECK_FALSE(ai_looks(b, 1234));
        CHECK_FALSE(alarmed_at(b, 1234, 70));
    }
    SUBCASE("guard") {
        b.reply("beastmaster.guard Wolf");
        ai_looks(b, 1234);
        b.seconds(1);
        CHECK(ordered(b, 1234) == 70u);
        CHECK(ai_looks(b, 1234));
        CHECK(alarmed_at(b, 1234, 70));
    }
}

TEST_CASE("go for: a whistle ends it, and a passive beast is told of nothing once its order is over") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    b.reply("beastmaster.mode passive");
    b.reply("beastmaster.attack");
    REQUIRE(ai_looks(b, 1234));
    SUBCASE("whistle") { b.reply("beastmaster.whistle"); }
    SUBCASE("time") { b.seconds(21); }
    a_tenth(b);
    in_state(b, 1234, kIdleState);
    ai_looks(b, 1234);
    b.seconds(2);
    CHECK_FALSE(ai_looks(b, 1234));
    CHECK(ordered(b, 1234) == 0u);
    CHECK_FALSE(alarmed_at(b, 1234, 70));
}

TEST_CASE("go for: a ridden beast is told of nothing") {
    RideRig b;
    b.mounted();
    armed(b, 1234);
    strolls_from(b, 1234, 0);
    creature(b, 70, 0, 6, kSkeletonFoe);
    b.look(1, 0, 11, 0, 0);
    b.reply("beastmaster.attack");
    deliver(b.r.fake, "HitEvent", hit(70, 1, -5));
    b.seconds(1);
    CHECK_FALSE(ai_looks(b, 1234));
}

TEST_CASE("go for: what hits you, your beasts on defending and aggressive go for at once") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    std::string mode;
    int32_t change = -5;
    SUBCASE("defending") { mode = "defending"; }
    SUBCASE("a blocked hit") { mode = "defending"; change = 0; }
    SUBCASE("a heal") { mode = "defending"; change = 5; }
    SUBCASE("aggressive") { mode = "aggressive"; }
    SUBCASE("passive") { mode = "passive"; }
    SUBCASE("assist") { mode = "assist"; }
    // aggressive ones would go by themselves for a foe this near: it is out of their 25 m
    place(b.r.fake, 70, 0, 10, 30);
    b.reply("beastmaster.mode " + mode);
    CHECK_FALSE(ai_looks(b, 1234));
    deliver(b.r.fake, "HitEvent", hit(70, 1, change));
    b.steps(1);
    const bool goes = change <= 0 && (mode == "defending" || mode == "aggressive");
    CHECK(ordered(b, 1234) == (goes ? 70u : 0u));
    CHECK(ai_looks(b, 1234) == goes);
}

TEST_CASE("go for: a beast in a fight stays with its foe when another hits you; no player, peaceful or far creature is gone for") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    uint32_t by = 70;
    SUBCASE("in a fight") { in_state(b, 1234, kCombatState); }
    SUBCASE("peaceful") { component<ecs::PacifiedState>(b.r.fake, 70).isPacified = true; }
    SUBCASE("far") { place(b.r.fake, 70, 0, 10, 45); }
    SUBCASE("a player") {
        add_player(b.r.fake, 2, 0xBB, 5, 10, 0);
        add_entity(b.r.fake, 2);
        by = 2;
    }
    SUBCASE("whistled back") { b.reply("beastmaster.whistle"); }
    deliver(b.r.fake, "HitEvent", hit(by, 1, -5));
    b.steps(1);
    CHECK(ordered(b, 1234) == 0u);
    CHECK_FALSE(ai_looks(b, 1234));
}

// ---- 1.37.0: found in the review of its last fixes ----
TEST_CASE("go for: an order ends in the moment its target is being tamed, and the beast has it no more on its list") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 15, 100);
    place(b.r.fake, 70, 0, 10, 60);
    b.look(1, 0, 10.5, 0, 0);
    b.seconds(1);
    b.reply("beastmaster.attack");
    REQUIRE(ordered(b, 1234) == 50u);
    REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
    a_tenth(b);
    CHECK_FALSE(held(b, 1234));
    CHECK_FALSE(alarmed_at(b, 1234, 50));
}

TEST_CASE("go for: the beasts of two players sent at one foe both stop when it falls or leaves the world") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    add_player(b.r.fake, 2, 0xBB, 3, 10, 0);
    add_entity(b.r.fake, 2);
    next_beast(b, 1235);
    b.reply("beastmaster.as 2 give boar");
    b.reply("beastmaster.as 2 call Boar");
    b.seconds(2);
    REQUIRE(b.r.fake.spawns.size() >= 2u);
    armed(b, 1235);
    b.reply("beastmaster.attack");
    b.reply("beastmaster.as 2 mode aggressive");
    b.seconds(1);
    REQUIRE(ordered(b, 1234) == 70u);
    REQUIRE(ordered(b, 1235) == 70u);
    SUBCASE("falls") {
        b.r.fake.attrs[{70, EMF_ATTR_HEALTH}] = 0;
        deliver(b.r.fake, "EntityDiedEvent", died_event(70));
        b.steps(1);
    }
    SUBCASE("leaves") {
        b.r.fake.components.erase({ecs::CurrentTransform::kHash, 70});
        b.r.fake.entities.erase(std::find(b.r.fake.entities.begin(), b.r.fake.entities.end(), 70u));
        b.seconds(1);
    }
    for (const uint32_t id : {1234u, 1235u}) {
        CAPTURE(id);
        CHECK_FALSE(held(b, id));
        CHECK_FALSE(alarmed_at(b, id, 70));
        CHECK(aggro_of(b, id).nextAllowedTargetChangeTime.value == 0);
    }
}

TEST_CASE("go for: beasts are not sent at the animal their owner feeds, not when it bites and not to hunt it; Attack still sends them") {
    for (const std::string mode : {"defending", "aggressive"}) {
        CAPTURE(mode);
        BeastRig b(kNatures);
        wolf_and_foe(b);
        b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
        place(b.r.fake, 70, 0, 10, 60);
        b.beast(50, kWolfGraph, 0, 5, kWildBeast, 100, 100);
        b.look(1, 0, 10.5, 0, 0);
        REQUIRE(says(b.reply("beastmaster.feed"), "You offer"));
        b.reply("beastmaster.mode " + mode);
        deliver(b.r.fake, "HitEvent", hit(50, 1, -5));
        b.seconds(2);
        CHECK(ordered(b, 1234) == 0u);
        b.reply("beastmaster.attack");
        CHECK(ordered(b, 1234) == 50u);
    }
}

TEST_CASE("go for: an animal that is being tamed leaves the lists of the beasts sent at it before, also of those sent at another since") {
    BeastRig b(kNatures);
    wolf_and_foe(b);
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, 15, 100);
    b.look(1, 0, 10.5, 0, 0);
    b.reply("beastmaster.attack");
    REQUIRE(ordered(b, 1234) == 50u);
    creature(b, 71, 5, 0, kSkeletonFoe);
    b.look(1, 0, 11, 0, 90);
    b.reply("beastmaster.attack");
    REQUIRE(ordered(b, 1234) == 71u);
    REQUIRE(alarmed_at(b, 1234, 50));
    b.look(1, 0, 10.5, 0, 0);
    REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
    a_tenth(b);
    CHECK_FALSE(alarmed_at(b, 1234, 50));
    CHECK(ordered(b, 1234) == 71u);
    CHECK(alarmed_at(b, 1234, 71));
}

TEST_CASE("speed: what holds a creature below a standstill while ours comes off is not forgotten") {
    SUBCASE("tamed") {
        BeastRig b;
        b.beast(50, kWolfGraph, 0, 5, kWildBeast, 20, 100);
        set_move_mul(b.r.fake, 50, -0.1f);  // held by the game: 1.1 taken off
        b.look(1, 0, 10.5, 0, 0);
        REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
        b.seconds(5);
        REQUIRE(b.noted("You tamed a wolf"));
        set_move_mul(b.r.fake, 50, move_mul(b.r.fake, 50) + 1.1f);  // over
        b.seconds(1);
        CHECK(move_mul(b.r.fake, 50) == doctest::Approx(1.0));
    }
    SUBCASE("a quick beast that is not ours any more") {
        BeastRig b(kNatures);
        at_factor(b, 1.1);
        ground(b, 1234, -1.1f);
        component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
        a_tenth(b);
        ground(b, 1234, 1.1f);
        CHECK(speed_of(b, 1234) == doctest::Approx(1.0));
    }
}

TEST_CASE("damage: a rescale to a level and an effect that starts in the same second leave the beast its own share") {
    BeastRig b(kNatures);
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).lastDamageMultiplier = 1.0f;
    slow_out(b, "fierce");
    const double own = 1.15 * 1.1;
    REQUIRE(damage_of(b, 1234) == doctest::Approx(own));
    live_of<ecs::DamageMod>(b, 1234).dataStorage[2] = 2.0f + 0.25f;
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).lastDamageMultiplier = 2.0f;
    b.seconds(2);
    CHECK(damage_of(b, 1234) == doctest::Approx(2.25 * own));
    live_of<ecs::DamageMod>(b, 1234).dataStorage[2] -= 0.25f;
    b.seconds(2);
    CHECK(damage_of(b, 1234) == doctest::Approx(2 * own));
}

TEST_CASE("damage: a beast that is not ours any more has the game's damage again, also when it is sent home in that moment") {
    BeastRig b(kNatures);
    slow_out(b, "fierce");
    REQUIRE(damage_of(b, 1234) == doctest::Approx(1.15 * 1.1));
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kSkeletonFoe);
    SUBCASE("noticed") {}
    SUBCASE("sent home") { b.reply("beastmaster.dismiss Wolf"); }
    b.seconds(3);
    CHECK(damage_of(b, 1234) == doctest::Approx(1.0));
}

TEST_CASE("wilds swap: a colour version whose taming broke off keeps its damage bonus when the game rescales it") {
    RollRig b;
    walked(b);
    b.roll(0.01);
    game_wolf(b, 50, 0, -40);
    component<ecs::DamageMod>(b.r.fake, 1234).dataStorage[2] = 2.0f;
    b.seconds(12);
    REQUIRE(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(2.5));
    place(b.r.fake, 1234, 0, 10, -40);
    component<ecs::ScaleComponent>(b.r.fake, 1234).uniformScale = 0.715f;
    add_entity(b.r.fake, 1234);
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kPlayerAlly);  // the channel
    b.seconds(2);
    component<ecs::Faction>(b.r.fake, 1234).faction = static_cast<emf::gen::FactionType>(kWildBeast);
    b.seconds(1);
    live_of<ecs::DamageMod>(b, 1234).dataStorage[2] = 3.0f;
    component<ecs::DynamicEnemyScaling>(b.r.fake, 1234).lastDamageMultiplier = 3.0f;
    b.seconds(2);
    CHECK(now_of<ecs::DamageMod>(b, 1234).dataStorage[2] == doctest::Approx(3.75));
}

TEST_CASE("reload: an animal held by a taming when the script loads anew walks again and is wild again") {
    for (const bool feed : {false, true}) {
        CAPTURE(feed);
        BeastRig b;
        b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
        b.beast(50, kWolfGraph, 0, 5, kWildBeast, feed ? 100 : 20, 100);
        component<ecs::SpawnTime>(b.r.fake, 50).spawnTime.value = kSpawnNs;
        set_move_mul(b.r.fake, 50, 1.0f);
        b.look(1, 0, 10.5, 0, 0);
        b.reply(feed ? "beastmaster.feed" : "beastmaster.tame");
        b.seconds(1);
        REQUIRE(move_mul(b.r.fake, 50) == 0.0f);
        b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
        b.seconds(2);
        CHECK(move_mul(b.r.fake, 50) == doctest::Approx(1.0));
        CHECK(b.faction(50) == kWildBeast);
        CHECK_FALSE(destroyed(b, 50));
    }
}

TEST_CASE("fell: a beast without health that is sent home before the game tells of its death rests all the same") {
    BeastRig b(kNatures);
    stroller_out(b);
    b.r.fake.attrs[{1234, EMF_ATTR_HEALTH}] = 0;
    b.reply("beastmaster.dismiss Wolf");
    deliver(b.r.fake, "EntityDiedEvent", died_event(1234));
    b.seconds(2);
    CHECK_MESSAGE(says(b.reply("beastmaster.list"), "rests"), b.reply("beastmaster.list"));
}

// ---- a bite the animal had begun when its taming started lands on itself (seen in game: a boar died of it) ----
namespace {
// A wolf 50 with `cur` of 100 health in front of player 1, its own minimum health `least`.
void to_tame(BeastRig& b, int32_t cur, int32_t least = 0) {
    b.r.fake.item_names[kLeanMeat] = "Food_T1_raw_bad_meat_LeanMeat";
    b.beast(50, kWolfGraph, 0, 5, kWildBeast, cur, 100);
    component<ecs::SpawnTime>(b.r.fake, 50).spawnTime.value = kSpawnNs;
    component<ecs::Health>(b.r.fake, 50).dataStorage[1] = least;
    set_move_mul(b.r.fake, 50, 1.0f);
    b.look(1, 0, 10.5, 0, 0);
}
// A blow of `n` on `id` as the game deals it: never under its minimum. Its health after it.
double blow(BeastRig& b, uint32_t id, double n) {
    auto& cur = b.r.fake.attrs[{id, EMF_ATTR_HEALTH}];
    cur = std::max<double>(floor_of(b, id), cur - n);
    return cur;
}
void reloaded(BeastRig& b) {
    b.edit_main("local wild_mod = require(\"wild\")\n", "-- reloaded\n");
    b.seconds(2);
}
}  // namespace

TEST_CASE("tame guard: an animal cannot die of its own bite while it is tamed; the game's minimum comes back 5 s after") {
    BeastRig b;
    to_tame(b, 20, 3);
    REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
    CHECK(blow(b, 50, 49) == 20);  // at once, before the next step
    b.seconds(1);
    CHECK(blow(b, 50, 49) == 20);
    b.seconds(3);
    REQUIRE(says(b.reply("beastmaster.list"), "1. Wolf - wolf"));
    CHECK(floor_of(b, 50) == 50);
    b.seconds(6);
    CHECK(floor_of(b, 50) == 3);
}

TEST_CASE("tame guard: a taming that breaks off gives the game's minimum back, and it can be killed") {
    BeastRig b;
    to_tame(b, 20, 3);
    REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
    b.steps(1);
    REQUIRE(floor_of(b, 50) == 20);
    place(b.r.fake, 1, 0, 10, -60);
    b.seconds(4);
    REQUIRE(b.faction(50) == kWildBeast);
    CHECK(floor_of(b, 50) == 3);
    CHECK(blow(b, 50, 49) == 3);
}

TEST_CASE("tame guard: a fed animal cannot die of a bite it had begun either, for its first 2 s") {
    BeastRig b;
    to_tame(b, 60, 3);
    REQUIRE(says(b.reply("beastmaster.feed"), "offer"));
    CHECK(blow(b, 50, 49) == 60);
    b.seconds(1);
    CHECK(floor_of(b, 50) == 60);
    SUBCASE("then it can fall again") {
        b.seconds(1);
        b.steps(40);
        CHECK(floor_of(b, 50) == 3);
        CHECK(blow(b, 50, 49) == 11);
    }
    SUBCASE("broken off before") {
        const EmfItemsRequest t = b.r.fake.takes.back();
        t.cb(kServer, t.entity, t.item, t.count, 0, t.user);  // no bait in the bag
        CHECK(floor_of(b, 50) == 3);
    }
}

TEST_CASE("tame guard: a script reload while an animal is tamed or fed, or just after, leaves the game's minimum on it") {
    BeastRig b;
    std::string how;
    SUBCASE("tamed") { how = "tame"; }
    SUBCASE("fed") { how = "feed"; }
    SUBCASE("just after") { how = "after"; }
    CAPTURE(how);
    to_tame(b, 20, 3);
    b.reply(how == "feed" ? "beastmaster.feed" : "beastmaster.tame");
    b.seconds(how == "after" ? 4 : 1);
    REQUIRE(floor_of(b, 50) == (how == "after" ? 50 : 20));
    reloaded(b);
    CHECK(floor_of(b, 50) == 3);
    CHECK(b.faction(50) == (how == "after" ? kPlayerAlly : kWildBeast));
    CHECK(move_mul(b.r.fake, 50) == doctest::Approx(1.0));
    if (how != "after") CHECK_FALSE(destroyed(b, 50));  // (one tamed is called anew)
}

TEST_CASE("tame guard: the saved line of a held animal reads with and without its minimum; another floor on it stays") {
    std::string more;
    int32_t want = 20;
    SUBCASE("a line of 1.37.0") {}
    SUBCASE("with the minimum") { more = ",3,20"; want = 3; }
    SUBCASE("the floor is not ours any more") { more = ",3,19"; }
    SUBCASE("nonsense after it") { more = ",x"; }
    CAPTURE(more);
    std::string token;  // this run of the game and the first session of the world
    {
        BeastRig a;
        to_tame(a, 20);
        a.reply("beastmaster.tame");
        a.seconds(1);
        std::smatch m;
        const std::string saved = a.saved();
        REQUIRE(std::regex_search(saved, m, std::regex("le (\\S+)-\\d+ 50 held,")));
        token = m[1];
    }
    BeastRig b;
    to_tame(b, 20, 20);
    b.r.fake.session = 2;
    component<ecs::Faction>(b.r.fake, 50).faction = static_cast<emf::gen::FactionType>(kPlayerAlly);
    set_move_mul(b.r.fake, 50, 0.0f);
    write(b.data, "le " + token + "-2 50 held," + std::to_string(kWildBeast) + ",-1.0000," + std::to_string(kSpawnNs) + more + "\n");
    fire_load(1);
    b.seconds(1);
    CHECK(b.faction(50) == kWildBeast);
    CHECK(move_mul(b.r.fake, 50) == doctest::Approx(1.0));
    CHECK(floor_of(b, 50) == want);
}

TEST_CASE("tame guard: the help with a first beast keeps its own hold through a taming, and the game's minimum comes back") {
    BeastRig b(kFirst);
    to_tame(b, 20, 2);
    b.seconds(1);
    REQUIRE(floor_of(b, 50) == 5);
    REQUIRE(says(b.reply("beastmaster.tame"), "Taming"));
    b.seconds(1);
    CHECK(floor_of(b, 50) == 5);
    b.seconds(3);
    REQUIRE(says(b.reply("beastmaster.list"), "1. Wolf - wolf"));
    CHECK(floor_of(b, 50) == 50);
    b.seconds(6);
    CHECK(floor_of(b, 50) == 2);
}

// ---- no text stops the Beasts window: the loader refuses a whole window for one text over its limit ----
namespace {
// Every language this version has, English, and one in which every letter takes two bytes ("ru").
std::filesystem::path language_files() {
    const char* other = std::getenv("EMF_MODS");
    return (other && *other ? std::filesystem::path(other) : std::filesystem::path(EMF_SOURCE_DIR) / "mods") / "beastmaster" / "languages";
}
std::string wide_language() {
    std::istringstream in(slurp((language_files() / "template.txt").wstring()));
    std::string out, en;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out += line;
        const auto colon = line.find(':');
        if (line.rfind("en: ", 0) == 0) {
            en = line.substr(4);
        } else if (colon != std::string::npos && line[0] != '#' && line.size() <= colon + 2) {
            out += line.size() == colon + 1 ? " " : "";
            int place = 0;
            for (size_t i = 0; i < en.size(); ++i) {
                if (en[i] == '{') ++place;
                if (en[i] == '\\' && i + 1 < en.size()) {
                    out += en.substr(i++, 2);
                } else if (!place && std::isalpha(static_cast<unsigned char>(en[i]))) {
                    out += "\xD0\xB6";
                } else {
                    out += en[i];
                }
                if (en[i] == '}') --place;
            }
        }
        out += "\n";
    }
    return out;
}
std::vector<std::string> all_codes() {
    std::vector<std::string> out{"en_us", "ru_ru"};
    for (const auto& f : std::filesystem::directory_iterator(language_files())) {
        const std::string name = f.path().stem().string();
        if (name != "template") out.push_back(name.size() > 2 ? name : name + "_" + (name == "pt" ? "pt" : name));
    }
    return out;
}
// They are in the rig's folder, and its game is in `code`.
void in_language(BeastRig& b, const std::string& code) {
    const auto dir = std::filesystem::path(b.folder) / "languages";
    std::filesystem::create_directories(dir);
    for (const auto& f : std::filesystem::directory_iterator(language_files()))
        std::filesystem::copy_file(f.path(), dir / f.path().filename(), std::filesystem::copy_options::overwrite_existing);
    write((dir / "ru.txt").wstring(), wide_language());
    b.r.fake.language = code;
}
const std::string kLongA = "Bartholomew-the-IIII", kLongB = "Wilhelmina-the-WWWWW";
// Two lions with 20 letter names, natures, quirks, family trees and `deeds`, for player `account`.
void storied(BeastRig& b, const std::string& account, const std::string& deeds) {
    std::string data;
    for (const std::string& name : {kLongA, kLongB}) {
        const std::string parent = "sabretooth:WWWWWWWWWWWWWWWWWWWW(sabretooth:MMMMMMMMMMMMMMMMMMMM,sabretooth:MMMMMMMMMMMMMMMMMMMM)";
        data += "b " + account + " sabretooth 0 0 " + name + "\na " + account + " " + name + "\ny " + account + " 450 " + name + "\nn " + account +
                (name == kLongA ? " skittish quick_learner,hunter 0 " : " reckless night_eyed,glutton 0 ") + name + "\nf " + account + " " + parent + "," +
                parent + " " + name + "\ndd " + account + " " + deeds + " " + name + "\n";
    }
    write(b.data, data + "s 1\ntd 9999\nd 20.0 10.0 0.0 -\n");
    b.r.fake.session = 2;
    fire_load(1);
    b.seconds(1);
}
const std::map<std::string, std::string> kEverything = {{"natures", "1"}, {"happiness", "1"}, {"armour", "1"}, {"abilities", "1"}, {"tactics", "1"}, {"breeding", "1"}};
const char* const kDeedsLeft = "1+ - foes:499,boss:4,saved:9,falls:9999999,run:99,best:99,trials:9999999,young:2";
const char* const kDeedsMost = "1+ renowned foes:9999999,boss:9999999,saved:9999999,falls:9999999,run:9999999,best:9999999,trials:9999999,champion:9999999,young:9999999";
bool whole_utf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC2 ? 2 : 0;
        if (n == 0 || i + n > s.size()) return false;
        for (size_t k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}
// What is clicked in the window: every page of it.
std::vector<std::string> every_page() {
    return {"active.1", "title", "pair", "pair.with." + kLongB, "active.2", "pair", "pair.cancel", "retrain", "release", "pack", "tab.journal", "tab.guide",
            "tab.stable"};
}
}  // namespace

TEST_CASE("window limits: every page of the Beasts window opens in every language, whatever a beast did and whatever it is called") {
    for (const std::string& code : all_codes()) {
        for (const char* deeds : {"1 - foes:1,run:1,best:1", kDeedsLeft, kDeedsMost}) {
            CAPTURE(code);
            CAPTURE(deeds);
            BeastRig b(kEverything);
            storied(b, kMine, deeds);
            at_stable(b);
            in_language(b, code);
            press(b, kE);
            REQUIRE(b.r.fake.windows.size() == 1u);
            bool forecast = false;
            for (const std::string& key : every_page()) {
                CAPTURE(key);
                const size_t drawn = b.r.fake.window_updates.size();
                click(b, key);
                REQUIRE_MESSAGE(b.r.fake.windows_refused.empty(), b.r.fake.windows_refused.front());
                REQUIRE(b.r.fake.window_updates.size() > drawn);
                for (const auto& t : shown(b).tips) forecast |= says(t, "Their young one can be");
                for (const auto& t : shown(b).tips) CHECK_MESSAGE(whole_utf8(t), t);
                for (const auto& t : shown(b).texts) CHECK_MESSAGE(whole_utf8(t), t);
            }
            if (code == "en_us") CHECK(forecast);
            CHECK(b.host->status(b.id) == "running");
        }
    }
}

TEST_CASE("window limits: in the game's look too, and on the game of a player who joined") {
    for (const std::string& code : all_codes()) {
        for (const bool joined : {false, true}) {
            CAPTURE(code);
            CAPTURE(joined);
            LookRig b(joined, kEverything);
            if (!joined) {
                storied(b, kMine, kDeedsLeft);
                at_stable(b);
                in_language(b, code);
                press(b, kE);
            } else {
                b.r.fake.net_peer_version = 1;
                with_offers(b.r.api);
                storied(b, "0x00000000000000bb", kDeedsLeft);
                at_stable(b);
                in_language(b, code);
                speaks(b, 2, 0xBB, code);
                from_player(b, 2, 0xBB, R"({"t":"stables","list":[],"look":true})");
                b.seconds(2);
                Fake::Off o = *last_offer(b, 960);
                o.cb(kServer, 2, 960, o.user);
                relay_down(b, 2);
            }
            REQUIRE(b.look("refused") == "refused ");
            for (const std::string& key : every_page()) {
                CAPTURE(key);
                b.look("ev click " + key);
                if (joined) {
                    relay_up(b, 2, 0xBB);
                    relay_down(b, 2);
                }
                REQUIRE(b.look("refused") == "refused ");
            }
            CHECK(b.host->status(b.id) == "running");
        }
    }
}

TEST_CASE("window limits: the text at a beast's deeds has the counts, the titles it has and the three nearest others") {
    BeastRig b;
    storied(b, kMine, "1 slayer foes:300,boss:7,saved:9,falls:4,run:2,best:20,trials:3,young:1");
    at_stable(b);
    press(b, kE);
    click(b, "active.1");
    std::string tip;
    for (const auto& t : shown(b).tips)
        if (says(t, "Together for")) tip = t;
    CHECK(tip == "Together for 9998 days\nBeaten: 300 foes, 7 bosses\nFalls: 4 (2 foes since the last)\nTrials won: 3, young ones: 1\n[x] the Slayer\n"
                 "[ ] the Guardian: beat 10 foes beside you while you are under a quarter of your health (9/10)\n"
                 "[ ] the Mighty: help to beat 500 foes (300/500)\n[ ] the Elder: have 3 young ones (1/3)");
    // the command still has all of them
    CHECK(says(b.reply("beastmaster.title " + kLongA), "the Champion: win the Champion trial"));
}

TEST_CASE("window limits: a text over a limit is cut at a whole letter; a key over it makes a row without clicks; too many rows end in ..") {
    BeastRig b;
    b.edit_main("local wild_mod = require(\"wild\")\n", R"lua(
emf.command("fit", "test", function(w, a)
	local t = require("text")
	local long = string.rep("\u{436}", 400)
	local def = { title = long, counter = long, rows = {}, detail = { { heading = long, subtitle = long } }, actions = {} }
	for i = 1, 300 do def.rows[i] = { row = "k" .. i, text = long, tooltip = long, trailing = long, badge = long } end
	def.rows[1] = { button = long, text = "a", tooltip = "b" }
	for i = 1, 20 do def.actions[i] = { button = "a" .. i, text = long } end
	local d = t.window(def)
	local r = d.rows[2]
	local function n(s) return #s .. (utf8.len(s) and "" or "!") .. (s:sub(-2) == ".." and "." or "") end
	local m = t.model({ title = long, rows = { { key = long, title = long, badge = long } }, card = { lines = { { v = long, tip = long } } } })
	emf.reply(table.concat({ n(d.title), n(d.counter), #d.rows, n(r.text), n(r.tooltip), n(r.trailing), n(r.badge), r.row, d.rows[1].button or "-", d.rows[1].text,
		d.rows[1].tooltip, d.rows[256].text, n(d.detail[1].heading), n(d.detail[1].subtitle), #d.actions, n(d.actions[1].text), #def.rows, #def.rows[2].text,
		n(m.title), #m.rows[1].key, n(m.rows[1].title), n(m.rows[1].badge), n(m.card.lines[1].v), n(m.card.lines[1].tip) }, " "))
end)
)lua");
    CHECK(b.reply("beastmaster.fit") ==
          "64. 64. 256 256. 512. 256. 48. k2 - a b .. 256. 256. 16 256. 300 800 64. 800 256. 48. 256. 512.");
}
