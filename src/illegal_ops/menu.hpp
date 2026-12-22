#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include "live.hpp"

namespace illegal_ops {
void say(const std::string& msg) { util::notify("%s", msg.c_str()); }
void logline(const std::string& msg) { util::log("%s", msg.c_str()); }
template<typename T> T resolveHook(HMODULE module,const char* name){
 auto addr=GetProcAddress(module,name);
 T fn{};
 static_assert(sizeof(fn)==sizeof(addr));
 std::memcpy(&fn,&addr,sizeof(fn));
 return fn;
}
live::Hook getHook(){
 auto module=GetModuleHandleW(L"ViceHook.dll");
 if(!module)return {};
 live::Hook h{};
 h.version=resolveHook<decltype(h.version)>(module,"getGameVersion");
 h.known=resolveHook<decltype(h.known)>(module,"gameStoryKnown");
 h.scripts=resolveHook<decltype(h.scripts)>(module,"scriptList");
 h.exists=resolveHook<decltype(h.exists)>(module,"nativeExists");
 h.init=resolveHook<decltype(h.init)>(module,"nativeInit");
 h.push=resolveHook<decltype(h.push)>(module,"nativePush64");
 h.call=resolveHook<decltype(h.call)>(module,"nativeCall");
 return h;
}

} // namespace illegal_ops

// Load the standard headers outside the private feature namespace.
#include "timers.hpp"
#include "sites.hpp"
#include <deque>
#include <chrono>
namespace illegal_ops {
#include "runtime.hpp"

int build() {
    int root = ui::create("Illegal Operations", "world_operations");
    auto group = [root](const char* title, const char* key, int first, int end) {
        int page = ui::create(title, key);
        ui::get(root).link(title, page, "Check timers or reset a single site or the whole gang.");
        std::vector<uint32_t> ids;
        for (int i = first; i < end; ++i) ids.push_back(ops::points[i].owner);
        ui::get(page).action("Check Site Timers", "Read only. See ViceHook.log for the results.",
            [ids, title] { rr4::start(ids, false, title); });
        ui::get(page).action("Reset All Gang Sites", "Experimental. Back up your save first. Free roam only. Respawn may be delayed.",
            [ids, title] { rr4::start(ids, true, title); });
        for (int i = first; i < end; ++i) {
            const auto site = ops::points[i];
            ui::get(page).action(std::string("Reset ") + site.name,
                "Experimental. Clears the site's cooldown, recovery and restock timers. Back up your save first.",
                [site] { rr4::start({site.owner}, true, site.name); });
        }
    };
    group("Kolt & Associates", "world_ops_kolt", 0, 5);
    group("Kingfishers", "world_ops_king", 5, ops::count);
    return root;
}
} // namespace illegal_ops
