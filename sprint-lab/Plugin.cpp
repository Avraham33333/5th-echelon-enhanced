// SPDX-License-Identifier: GPL-3.0-only
// Sprint Lab 3.3 | Steam DX11 build 2425, x86
// Adjust the local player's two sprint timing operands and speed-history
// operand. The game still computes input, target, gain, blend and body yaw.
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <array>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <memory>
#include "safetyhook.hpp"
#include "BuildCheck.hpp"
#include "NativeTime.hpp"
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "user32.lib")

namespace {
using U = uintptr_t;
static_assert(sizeof(U) == 4);
constexpr U rva(U location) { return location - 0x400000; }
constexpr U sam = rva(0x2ad1bcc), spy = rva(0x2ad3234);
constexpr U movement = rva(0x2bc3c74), control = rva(0x2ac53ec);
constexpr double offsetRadians = 0.00009587526437826455;
U base{};
std::atomic<bool> ready{false};
std::atomic_flag initOnce = ATOMIC_FLAG_INIT;

template<typename T> T get(U address) noexcept {
    return *reinterpret_cast<const volatile T*>(address);
}
inline float scalar(U address) noexcept { return get<float>(address); }

struct Player {
    U actor{}, controller{}, world{}, info{}, memory{};
    unsigned mode{};
    bool operator==(const Player&) const = default;
};
struct Tick {
    Player owner{};
    U window{}, motion{}, record{}, frame{};
    float dt{}, adjusted{};
};
thread_local Tick pending{};
thread_local Player historyOwner{};
thread_local native::History history{};

#ifdef SPRINT_TEST
U testWindow = 1;
U foreground() noexcept { return testWindow; }
#else
U foreground() noexcept {
    const auto window = GetForegroundWindow();
    DWORD process = 0;
    return window && GetWindowThreadProcessId(window, &process) &&
        process == GetCurrentProcessId() ? U(window) : 0;
}
#endif

// ESam covers campaign, Paladin and all four co-op mission types.
// Only EMPSpy is eligible in SvM. A host also simulates remote actors,
// so verify the local bit, network role and both sides of pawn ownership.
// No lobby, session, player count or host status is needed for steering.
bool identify(U actor, Player& p) noexcept {
    if (!actor) return false;
    const auto klass = get<U>(actor);
    if ((klass != base + sam && klass != base + spy) ||
        !(get<unsigned>(actor + 0x5c) & 0x800000) ||
        get<unsigned char>(actor + 0x4d) == 2) return false;
    const auto c = get<U>(actor + 0x938), world = get<U>(actor + 0x144);
    if (!c || !world || get<U>(c) != base + control || get<U>(c + 0x520) != actor)
        return false;
    const auto info = get<U>(world + 0x6d0), mem = get<U>(actor + 0x93c);
    if (!info || !mem || get<U>(mem + 0x28) != actor) return false;
    const unsigned mode = get<unsigned char>(info + 0x37c);
    if (klass == base + spy ? (mode < 6 || mode > 10) : mode > 5) return false;
    p = {actor, c, world, info, mem, mode};
    return true;
}

bool sprinting(const Player& p) noexcept {
    const float speed = scalar(p.actor + 0x6b4), sprint = scalar(p.actor + 0x1744);
    const float amount = scalar(p.controller + 0x584);
    const double x = scalar(p.controller + 0x578), y = scalar(p.controller + 0x57c);
    const double magnitude2 = x*x + y*y;
    return (get<unsigned>(p.memory + 0x48) & 0x80000000u) &&
        speed > 200 && speed < 3000 && sprint > 0 && std::isfinite(sprint) &&
        amount > 0 && amount <= 1.05 && magnitude2 > .0001 && magnitude2 < 4;
}

// Scope the three substitutions to one local movement tick. The after-tick
// callback discards unused operands even on branches that skip heading.
void beforeTick(SafetyHookContext& r) noexcept {
    pending = {};
    if (!ready.load(std::memory_order_acquire) || !r.ebp) return;
    __try {
        Player owner{};
        if (!identify(r.esi, owner)) return;
        const U window = foreground();
        const float dt = scalar(r.ebp + 8);
        if (owner != historyOwner) { history.clear(); historyOwner = owner; }
        if (!window || !(dt >= .001f && dt <= .05) || !sprinting(owner)) {
            history.clear();
            return;
        }
        pending = {owner, window, 0, 0, 0, dt, 0};
    } __except (EXCEPTION_EXECUTE_HANDLER) { pending = {}; history.clear(); }
}
void afterTick(SafetyHookContext&) noexcept { pending = {}; }

// Re-read the actual owner, mode, input and movement state at each use.
// Neither another character's tick nor a transition inherits an adjustment.
bool allowed(const Tick& t, U m, U f, U frame) noexcept {
    Player current{};
    if (!m || !f || !frame || !ready.load() || !t.window || t.window != foreground() ||
        !identify(t.owner.actor, current) || current != t.owner || !sprinting(current) ||
        get<U>(m) != base + movement || get<U>(m + 0x48) != current.actor ||
        get<U>(frame + 12) != f || scalar(frame + 8) != t.dt ||
        get<unsigned char>(f) != 1 || get<unsigned>(m + 0x880) != 0) return false;
    const unsigned special = get<unsigned>(m + 0x888);
    return special != 1 && special != 2 && special != 5 &&
        scalar(current.actor + 0x17a0) <= 0 && scalar(current.actor + 0x1740) == 0 &&
        std::isfinite(scalar(f + 0x34)) && std::isfinite(scalar(m + 0x450));
}

// The speed-gain routine reuses its own stack arguments. Its caller still
// has the original movement frame. Only the scratch magnitude may change.
void onHistory(SafetyHookContext& r) noexcept {
    const auto& t = pending;
    if (!t.owner.actor || t.motion || !r.ebp || !r.ebx || !r.edi || !r.esi) return;
    __try {
        if (get<U>(r.ebp + 4) != base + rva(0x15ad1c8)) return;
        const U frame = get<U>(r.ebp), m = r.esi, f = r.edi, store = r.ebx;
        if (!allowed(t, m, f, frame) || get<U>(t.owner.actor + 0x12a4) != store ||
            get<U>(store + 0x28) != t.owner.actor) { history.clear(); return; }
        const U ring = store + 0x4b8;
        const unsigned cursor = get<unsigned>(ring + 0x240);
        if (cursor >= native::samples) { history.clear(); return; }
        const unsigned slot = (cursor + 1) % native::samples;
        const native::Vector v{scalar(ring + slot*12), scalar(ring + slot*12 + 4)};
        const double stamp = scalar(ring + 0x1b0 + slot*4);
        const native::Vector original{scalar(r.ebp - 0x3c), scalar(r.ebp - 0x38)};
        const float raw = r.xmm0.f32[0];
        const native::Identity id{t.owner.actor, t.owner.world, m, ring, t.owner.mode, t.window};
        if (!(std::abs(native::length(original) - raw) < .01)) { history.clear(); return; }
        if (!history.push(id, slot, stamp, t.dt, v)) return;
        native::Vector corrected{};
        double coverage{};
        if (!history.resample(original, corrected, coverage)) return;
        const float value = static_cast<float>(native::length(corrected));
        if (value >= 0 && value <= 3000 && value != raw && allowed(t, m, f, frame))
            r.xmm0.f32[0] = value;
    } __except (EXCEPTION_EXECUTE_HANDLER) { pending = {}; history.clear(); }
}

// Each call gets its own copy of the simulation interval. The stack slot,
// shared clocks and the native turn limit remain untouched.
void primaryTiming(SafetyHookContext& r) noexcept {
    auto& t = pending;
    const U m = r.ebx, f = r.esi;
    if (!t.owner.actor || t.motion || !m || r.ecx != m || r.xmm0.f32[0] != t.dt) return;
    __try {
        if (!allowed(t, m, f, r.ebp)) return;
        t.motion = m;
        t.record = f;
        t.frame = r.ebp;
        const float adjusted = native::springSeconds(t.dt, scalar(m + 0x458));
        if (adjusted > t.dt) {
            t.adjusted = adjusted;
            r.xmm0.f32[0] = adjusted;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { pending = {}; history.clear(); }
}

// Both secondary reset springs use the original game's reload. Match the
// primary adjustment exactly once, skipping direct resets and invalid gains.
void secondaryTiming(SafetyHookContext& r) noexcept {
    auto& t = pending;
    const U m = r.ebx, f = r.esi;
    if (!t.adjusted || m != t.motion || r.ecx != m || f != t.record || r.ebp != t.frame) return;
    __try {
        const float adjusted = t.adjusted;
        t.adjusted = 0;
        if (r.xmm0.f32[0] != t.dt || !allowed(t, m, f, r.ebp) ||
            (get<unsigned>(m + 0x100) & 0x200000u) ||
            !std::isfinite(scalar(f + 0x54)) || !std::isfinite(scalar(f + 0x38)) ||
            !std::isfinite(scalar(m + 0x464)) || !std::isfinite(scalar(m + 0x474))) return;
        if (adjusted == native::springSeconds(t.dt, scalar(m + 0x46c)) &&
            adjusted == native::springSeconds(t.dt, scalar(m + 0x47c)))
            r.xmm0.f32[0] = adjusted;
    } __except (EXCEPTION_EXECUTE_HANDLER) { pending = {}; history.clear(); }
}

// Called only while installing the plugin or running the offline tests.
bool matches(const void* data, unsigned length, const char* expected) noexcept {
    unsigned char digest[32]{};
    if(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                  static_cast<PUCHAR>(const_cast<void*>(data)), length, digest, sizeof digest) < 0) return false;
    constexpr char hex[]="0123456789abcdef";
    for (unsigned i=0; i<sizeof digest; ++i)
        if (expected[i*2]!=hex[digest[i]>>4] || expected[i*2+1]!=hex[digest[i]&15]) return false;
    return true;
}

struct Site { U offset; unsigned size; const char* digest; safetyhook::MidHookFn callback; };
constexpr Site sites[] = {
    {rva(0xdb3949),5,"d83017a49d704a9bfe3c1df70f0fe98239a54737afc160a5e7fb6d54addbd315",beforeTick},
    {rva(0x15ad1d1),5,"7bc7bdbfe7843a8422de1c6aadf4f6b859481739f8204455457b5d3bc045bce3",primaryTiming},
    {rva(0xdb395b),10,"2f39f8c05a75ce93efae54808067d28bf06279fe1ad5d310f478e0420decdff7",afterTick},
    {rva(0x154a7cf),5,"bf109319f7d5115be8ec99be7b43c87eef3a93ece2c26fc977160984f02b763d",onHistory},
    {rva(0x15ad1e7),5,"7bc7bdbfe7843a8422de1c6aadf4f6b859481739f8204455457b5d3bc045bce3",secondaryTiming}
};

bool layout(U image) {
    if(get<double>(image+rva(0x29f7a20))!=offsetRadians) return false;
    for(const auto& site:sites)
        if(!matches(reinterpret_cast<const void*>(image+site.offset),site.size,site.digest)) return false;
    auto slot=[image](U at,U expected){const U x=get<U>(image+at);return x==expected || x==image+rva(expected);};
    if(!slot(sam+0xac,0xdb3560) || !slot(spy+0xac,0xd14d00) ||
       !slot(movement+0x94,0x15d64c0) || !slot(movement+0x28c,0x1549e30)) return false;
    // Verify the surrounding calls and exclude overlapping corrections.
    // Only fingerprints of the supported image are distributed.
    struct Region { U offset; unsigned size; const char* digest; };
    constexpr Region regions[] = {
        {rva(0x15ad1c8), 27, "28992d79e56b4b1e3c691e99bb1ec5de811820a419ee7862a50d542d75ded350"}, // firstCall
        {rva(0x15ad1de), 27, "3135c9e4aad51b4bef4c2d7558aeb87dde3facaea4801eb67a812f479ce16375"}, // secondCall
        {rva(0x14d8fb1), 89, "de7af9611e52afe66a8aea6b4c1015a092b5e865b9cd22e5e872afad80209554"}, // cascade
        {rva(0x154a788), 11, "d97ce31a4fc28edf4a2ebed9180de86c11eb8fd8bcb965b901ae6b0ada5ac904"}, // ringCall
        {rva(0x500944), 10, "f3c3b9f7a00119ebd4d9bd32d097a58b0f95ba5615765f33488dea661b9c8ab2"}, // velocityReset
        {rva(0x14d8ec7), 4, "21b3d1fc5f205585ed45ded53cf3ba21ebb9bad5d5355cba13f6828ecc753650"}, // previous correction check
        {rva(0x1500444), 4, "04f1f2940dd9d948a70e184e909d384be2669fd8e530cdaaa66cdfe94d635311"}, // previous correction check
        {rva(0x1d00f64), 4, "4370ed250901c8eb968949815b7880dbbedc9452f450798c43f0d0ca26cf1262"}, // previous correction check
    };
    for(const auto& region:regions)
        if(!matches(reinterpret_cast<const void*>(image+region.offset),region.size,region.digest)) return false;
    return true;
}

// Launcher opt-in is a complete one-line marker beside the plugin.
// Use the executable directory. Never look in the current working directory.
bool enabledForGame(const wchar_t* exe) noexcept {
    constexpr wchar_t leaf[] = L"scripts\\BlacklistSprintLab.enabled";
    constexpr char expected[] = "ControllerSprintTurn=1\n";
    if (!exe) return false;
    const auto slash = wcsrchr(exe, L'\\');
    if (!slash || _wcsicmp(slash + 1, L"Blacklist_DX11_game.exe")) return false;
    const size_t prefix = slash + 1 - exe;
    wchar_t path[MAX_PATH]{};
    if (prefix + std::size(leaf) > std::size(path)) return false;
    std::wmemcpy(path, exe, prefix);
    std::wmemcpy(path + prefix, leaf, std::size(leaf));
    const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                    FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    DWORD count = 0;
    char text[sizeof expected]{};
    const bool enabled = GetFileType(file) == FILE_TYPE_DISK &&
        GetFileInformationByHandle(file, &info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) &&
        info.nFileSizeHigh == 0 && info.nFileSizeLow == sizeof expected - 1 &&
        ReadFile(file, text, sizeof text, &count, nullptr) && count == sizeof expected - 1 &&
        !std::memcmp(text, expected, count);
    CloseHandle(file);
    return enabled;
}

#ifndef SPRINT_TEST
using Hooks = std::array<SafetyHookMid, std::size(sites)>;
void start() {
    wchar_t path[MAX_PATH]{};
    const auto n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH || !enabledForGame(path) || !hashOK(path)) return;
    base = U(GetModuleHandleW(nullptr));
    if (!base || !layout(base)) return;
    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&start), &pinned)) return;
    auto hooks = std::make_unique<Hooks>();
    for (size_t i = 0; i < hooks->size(); ++i) {
        const auto& s = sites[i];
        auto& h = (*hooks)[i];
        h = safetyhook::create_mid(reinterpret_cast<void*>(base + s.offset), s.callback,
                                   SafetyHookMid::StartDisabled);
        if (!h || h.original_bytes().size() != s.size ||
            !matches(h.original_bytes().data(), s.size, s.digest)) return;
    }
    for (auto& h : *hooks) if (!h.enable()) return;
    // Pinned for the process lifetime. Failed installation instead destroys
    // the complete group while ready is false, unwinding enabled sites.
    hooks.release();
    ready.store(true, std::memory_order_release);
}
#endif
}
#ifndef SPRINT_TEST
// Data-only compatibility marker. The launcher can inspect it without
// loading this ASI or calling any plugin code.
extern "C" __declspec(dllexport) const char BlacklistSprintOptionV1[] = "BlacklistSprintOptionV1";
extern "C" __declspec(dllexport) void InitializeASI() noexcept {
    if (!initOnce.test_and_set()) try { start(); } catch (...) {}
}
#endif
