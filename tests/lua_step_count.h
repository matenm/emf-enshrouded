// What a Lua mod's world steps cost, counted (no clock): calls into the host (world:..., emf....), component fields
// read or written, entity ids copied (world:entities()) and Lua instructions, per step and per part of the step.
// Beastmaster names its parts itself (perf.lua's run).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "lua_host/host_impl.h"

namespace {
// Host keeps its Impl private; a test reaches it through an explicit instantiation.
template <std::unique_ptr<emf::lua::Host::Impl> emf::lua::Host::* Member>
struct OpenHost {
    friend emf::lua::Host::Impl& impl_of(emf::lua::Host& h) { return *(h.*Member); }
};
emf::lua::Host::Impl& impl_of(emf::lua::Host& h);
template struct OpenHost<&emf::lua::Host::impl_>;

struct StepCost {
    uint64_t calls = 0, fields = 0, ids = 0, lua = 0;
    void add(const StepCost& o) { calls += o.calls, fields += o.fields, ids += o.ids, lua += o.lua; }
    void worst(const StepCost& o) {
        calls = (std::max)(calls, o.calls), fields = (std::max)(fields, o.fields);
        ids = (std::max)(ids, o.ids), lua = (std::max)(lua, o.lua);
    }
};

class StepCount {
public:
    struct Part {
        StepCost now, total, worst;
        size_t worst_at = 0;  // the step of the most calls
    };
    static constexpr int kEvery = 50;  // Lua instructions are counted in steps of this many

    // Counts in script `id` of `host` from now on (a reload of the script ends it).
    StepCount(emf::lua::Host& host, const std::string& id) {
        L_ = impl_of(host).find(id)->L;
        one() = this;
        names_.push_back("other");
        wrap_meta("emf.world");
        for (const char* m : {"emf.proxy", "emf.array"}) {
            luaL_getmetatable(L_, m);
            for (const char* k : {"__index", "__newindex"}) wrap(-1, k, 1, "");
            lua_pop(L_, 1);
        }
        lua_getglobal(L_, "emf");
        wrap_all("emf.");
        lua_pop(L_, 1);
        lua_pushcfunction(L_, &StepCount::enter);
        lua_setglobal(L_, "step_count_enter");
        lua_pushcfunction(L_, &StepCount::leave);
        lua_setglobal(L_, "step_count_leave");
        const char* run = "require('perf').run = function(name, fn, ...) "
                          "return step_count_leave(step_count_enter(name), fn(...)) end";
        const int ran = luaL_dostring(L_, run);
        REQUIRE(ran == LUA_OK);
        lua_sethook(L_, &StepCount::instructions, LUA_MASKCOUNT, kEvery);
    }
    ~StepCount() { one() = nullptr; }  // the script goes on without counting
    StepCount(const StepCount&) = delete;
    StepCount& operator=(const StepCount&) = delete;

    // Everything counted since the last call was one step.
    void end_step() {
        StepCost all;
        for (auto& [name, p] : parts) {
            all.add(p.now);
            if (p.now.calls > p.worst.calls) p.worst_at = steps;
            p.total.add(p.now);
            p.worst.worst(p.now);
            p.now = {};
        }
        for (const auto& [what, n] : calls_) by_call[what] += n;
        if (all.calls > worst.calls) worst_at = steps, worst_calls = std::move(calls_);
        calls_.clear();
        total.add(all);
        worst.worst(all);
        if (watch && all.lua == worst.lua) worst_lines = std::move(lines_);
        lines_.clear();
        ++steps;
    }
    // What was counted since the last step is left out.
    void skip() {
        for (auto& [name, p] : parts) p.now = {};
        lines_.clear(), calls_.clear();
    }
    void clear() {
        parts.clear(), by_call.clear(), calls_.clear(), worst_calls.clear(), worst_lines.clear();
        total = worst = {};
        steps = worst_at = 0;
    }
    double average(uint64_t StepCost::* what) const { return steps ? static_cast<double>(total.*what) / static_cast<double>(steps) : 0; }

    std::string text(const char* title) const {
        std::string out = std::string("\n") + title + ", " + std::to_string(steps) + " steps (average / worst step)\n";
        auto line = [&](const std::string& name, const StepCost& t, const StepCost& w, size_t at) {
            const double n = static_cast<double>(steps ? steps : 1);
            char b[256];
            std::snprintf(b, sizeof b, "%-20s calls %8.1f /%7llu   fields %7.1f /%7llu   ids %8.1f /%7llu   lua %9.0f /%8llu   at %zu\n",
                          name.c_str(), t.calls / n, static_cast<unsigned long long>(w.calls), t.fields / n,
                          static_cast<unsigned long long>(w.fields), t.ids / n, static_cast<unsigned long long>(w.ids), t.lua / n,
                          static_cast<unsigned long long>(w.lua), at);
            out += b;
        };
        line("whole step", total, worst, worst_at);
        std::vector<std::pair<uint64_t, std::string>> order;
        for (const auto& [name, p] : parts)
            if (p.total.lua + p.total.calls) order.push_back({p.total.lua + p.total.calls * 20, name});
        std::sort(order.rbegin(), order.rend());
        for (const auto& [w, name] : order) {
            const Part& p = parts.at(name);
            line(name, p.total, p.worst, p.worst_at);
        }
        std::vector<std::pair<uint64_t, std::string>> calls;
        for (const auto& [what, n] : by_call) calls.push_back({n, what});
        std::sort(calls.rbegin(), calls.rend());
        for (size_t i = 0; i < calls.size() && i < 25; ++i)
            out += "  " + calls[i].second + ": " + std::to_string(calls[i].first / (steps ? steps : 1)) + " a step\n";
        std::vector<std::pair<uint64_t, std::string>> most;
        for (const auto& [what, n] : worst_calls) most.push_back({n, what});
        std::sort(most.rbegin(), most.rend());
        for (size_t i = 0; i < most.size() && i < 10; ++i)
            out += "  step of the most calls: " + most[i].second + ": " + std::to_string(most[i].first) + "\n";
        std::vector<std::pair<uint64_t, std::string>> lines;
        for (const auto& [where, n] : worst_lines) lines.push_back({n, where});
        std::sort(lines.rbegin(), lines.rend());
        for (size_t i = 0; i < lines.size() && i < 15; ++i)
            out += "  worst step: " + lines[i].second + ": " + std::to_string(lines[i].first) + " instructions\n";
        return out;
    }

    std::map<std::string, Part> parts;
    std::map<std::string, uint64_t> by_call;      // "<part> <function>" -> calls
    std::map<std::string, uint64_t> worst_calls;  // the same in the step of the most calls
    StepCost total, worst;
    size_t steps = 0, worst_at = 0;
    bool watch = false;                           // keep where the step of the most instructions spent them
    std::map<std::string, uint64_t> worst_lines;  // "<file>:<line of the function>" -> instructions

private:
    static StepCount*& one() {
        static StepCount* c = nullptr;
        return c;
    }
    StepCost& here() { return parts[names_.back()].now; }
    static void instructions(lua_State* L, lua_Debug* ar) {
        StepCount* c = one();
        if (!c) return;
        c->here().lua += kEvery;
        if (!c->watch || !lua_getinfo(L, "S", ar)) return;
        const std::string src = ar->short_src;
        c->lines_[src.substr(src.find_last_of("\\/") + 1) + ":" + std::to_string(ar->linedefined)] += kEvery;
    }
    static int enter(lua_State* L) {
        if (one()) one()->names_.push_back(luaL_checkstring(L, 1));
        return 0;
    }
    static int leave(lua_State* L) {  // (nil, the part's results ...): the results pass through
        if (one() && one()->names_.size() > 1) one()->names_.pop_back();
        return lua_gettop(L) - 1;
    }
    // Upvalues: the function, 0 a call / 1 a field, its name.
    static int counted(lua_State* L) {
        StepCount* c = one();
        const bool field = lua_tointeger(L, lua_upvalueindex(2)) == 1;
        const char* name = lua_tostring(L, lua_upvalueindex(3));
        if (c && field) ++c->here().fields;
        if (c && !field) {
            ++c->here().calls;
            ++c->calls_[c->names_.back() + " " + name];
        }
        lua_pushvalue(L, lua_upvalueindex(1));
        lua_insert(L, 1);
        lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
        if (c && !field && std::string(name) == "world:entities") c->here().ids += lua_rawlen(L, -1);
        return lua_gettop(L);
    }
    void wrap(int table, const char* key, int kind, const std::string& name) {
        table = lua_absindex(L_, table);
        lua_getfield(L_, table, key);
        lua_pushinteger(L_, kind);
        lua_pushstring(L_, name.c_str());
        lua_pushcclosure(L_, &StepCount::counted, 3);
        lua_setfield(L_, table, key);
    }
    void wrap_all(const std::string& before) {  // every function of the table on top
        std::vector<std::string> keys;
        lua_pushnil(L_);
        while (lua_next(L_, -2)) {
            if (lua_isfunction(L_, -1) && lua_type(L_, -2) == LUA_TSTRING) keys.push_back(lua_tostring(L_, -2));
            lua_pop(L_, 1);
        }
        for (const auto& k : keys) wrap(-1, k.c_str(), 0, before + k);
    }
    void wrap_meta(const char* meta) {
        luaL_getmetatable(L_, meta);
        lua_getfield(L_, -1, "__index");
        wrap_all("world:");
        lua_pop(L_, 2);
    }
    lua_State* L_ = nullptr;
    std::vector<std::string> names_;
    std::map<std::string, uint64_t> lines_;
    std::map<std::string, uint64_t> calls_;  // since the last step
};

// How many entries each table of script `id` holds that can be reached from its loaded modules and its registered
// functions (their upvalues too): "<way there>" -> entries. Weak tables are not looked into.
// `keys` (optional): "<way there>" -> its keys, as far as 600 characters go.
std::map<std::string, size_t> lua_table_sizes(emf::lua::Host& host, const std::string& id,
                                              std::map<std::string, std::string>* keys = nullptr) {
    lua_State* L = impl_of(host).find(id)->L;
    lua_gc(L, LUA_GCCOLLECT, 0);
    std::map<std::string, size_t> out;
    std::set<const void*> had;
    const int top = lua_gettop(L);
    lua_newtable(L);  // the values still to look at, with their ways beside them
    const int todo = top + 1;
    std::vector<std::string> ways;
    auto later = [&](const std::string& way) {  // takes the value on top
        const int t = lua_type(L, -1);
        if ((t == LUA_TTABLE || t == LUA_TFUNCTION) && had.insert(lua_topointer(L, -1)).second) {
            ways.push_back(way);
            lua_rawseti(L, todo, static_cast<lua_Integer>(ways.size()));
        } else {
            lua_pop(L, 1);
        }
    };
    lua_pushvalue(L, LUA_REGISTRYINDEX);
    later("registry");
    for (size_t i = 0; i < ways.size(); ++i) {
        const std::string way = ways[i];
        lua_rawgeti(L, todo, static_cast<lua_Integer>(i + 1));
        const int at = lua_gettop(L);
        if (lua_type(L, at) == LUA_TFUNCTION) {
            for (int u = 1;; ++u) {
                const char* name = lua_getupvalue(L, at, u);
                if (!name) break;
                later(way + "^" + name);
            }
        } else if (lua_topointer(L, at) != lua_topointer(L, todo)) {
            bool weak = false;
            if (lua_getmetatable(L, at)) {
                lua_getfield(L, -1, "__mode");
                weak = !lua_isnil(L, -1);
                lua_pop(L, 2);
            }
            size_t n = 0;
            std::string held;
            lua_pushnil(L);
            while (lua_next(L, at)) {
                ++n;
                std::string key = "?";
                if (lua_type(L, -2) == LUA_TSTRING) key = lua_tostring(L, -2);
                else if (lua_isinteger(L, -2)) key = std::to_string(lua_tointeger(L, -2));
                if (keys && held.size() < 600) held += key + " ";
                if (weak) lua_pop(L, 1);
                else later(way + "." + key);
            }
            out[way] = n;
            if (keys) (*keys)[way] = held;
        }
        lua_settop(L, at - 1);
    }
    lua_settop(L, top);
    return out;
}
}  // namespace
