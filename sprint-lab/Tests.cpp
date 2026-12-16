// SPDX-License-Identifier: GPL-3.0-only
// All callbacks are exercised on synthetic local data and instructions.
// The supported game image is mapped read-only and never executed here.
#define SPRINT_TEST
#include "Plugin.cpp"
#include <cstdio>
#include <cstdlib>
#include <string>

static void check(bool result, const char* label) {
    if (!result) { std::printf("FAIL %s\n", label); std::exit(1); }
    std::printf("PASS %s\n", label);
}
static void gateTests() {
    wchar_t cwd[MAX_PATH]{};
    const auto n = GetCurrentDirectoryW(MAX_PATH, cwd);
    check(n && n < MAX_PATH, "read test directory");
    const auto folder = std::wstring(cwd) + L"\\gate-" + std::to_wstring(GetCurrentProcessId());
    const auto scripts = folder + L"\\scripts";
    const auto file = scripts + L"\\BlacklistSprintLab.enabled";
    const auto path = folder + L"\\Blacklist_DX11_game.exe";
    check(file.size() < MAX_PATH && CreateDirectoryW(folder.c_str(), nullptr) &&
          CreateDirectoryW(scripts.c_str(), nullptr), "fresh isolated switch fixture");
    check(!enabledForGame(path.c_str()) && !enabledForGame(L"Blacklist_DX11_game.exe") &&
          !enabledForGame(nullptr), "missing marker and missing directory default off");
    const std::string expected = "ControllerSprintTurn=1\n";
    auto verify = [&](const std::string& data, bool on) {
        HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD count = 0;
        if (f == INVALID_HANDLE_VALUE || !WriteFile(f, data.data(), DWORD(data.size()), &count, nullptr) ||
            count != data.size() || enabledForGame(path.c_str())) std::exit(1);
        CloseHandle(f);
        const bool ok = enabledForGame(path.c_str()) == on &&
            !enabledForGame((folder + L"\\other_game.exe").c_str());
        if (!DeleteFileW(file.c_str()) || !ok) std::exit(1);
    };
    verify(expected, true);
    verify("", false);
    verify("ControllerSprintTurn=0\n", false);
    verify("ControllerSprintTurn=1", false);
    verify("ControllerSprintTurn=1\r\n", false);
    verify("\xEF\xBB\xBF" + expected, false);
    verify(expected + '\0', false);
    verify(expected + expected, false);
    verify("controllerSprintTurn=1\n", false);
    check(!enabledForGame(path.c_str()) && RemoveDirectoryW(scripts.c_str()) &&
          RemoveDirectoryW(folder.c_str()), "exact LF switch only, locked, extra, malformed or wrong executable stay off");
}

struct Memory {
    unsigned char p[0x1800], ctrl[0x600], memory[0x80], world[0x700], info[0x400],
                  m[0x900], data[0x100], outer[20], inner[20], store[0x710], gainStack[128];
};
static Memory a{}, copy{};
template<class T> static void put(unsigned char* pos, unsigned off, T v) {
    std::memcpy(pos + off, &v, sizeof v);
}
static void setup(unsigned char mode = 0) {
    a = {};
    pending = {};
    history.clear();
    ready = true;
    base = 0x400000;
    testWindow = 1;
    put(a.p, 0, base + (mode >= 6 ? spy : sam));
    put(a.p, 0x5c, 0x800000u); put(a.p, 0x144, U(a.world));
    put(a.p, 0x938, U(a.ctrl)); put(a.p, 0x93c, U(a.memory)); put(a.memory, 0x28, U(a.p));
    put(a.memory, 0x48, 0x80000000u); put(a.p, 0x1744, 2.f);
    put(a.p, 0x6b4, 460.f); put(a.world, 0x6d0, U(a.info)); a.info[0x37c] = mode;
    put(a.ctrl, 0, base + control); put(a.ctrl, 0x520, U(a.p)); put(a.ctrl, 0x144, U(a.world));
    put(a.ctrl, 0x578, .5f); put(a.ctrl, 0x57c, .8660254f); put(a.ctrl, 0x584, 1.f);
    put(a.m, 0, base + movement); put(a.m, 0x48, U(a.p)); put(a.m, 0x458, 180.f);
    put(a.m, 0x46c, 300.f); put(a.m, 0x47c, 240.f); put(a.data, 0x54, .75f);
    put(a.data, 0x34, 1.f); put(a.data, 0x38, 2.f); a.data[0] = 1;
    put(a.inner, 12, U(a.data));
    put(a.p, 0x12a4, U(a.store)); put(a.store, 0x28, U(a.p));
    put(a.gainStack, 96, U(a.inner)); put(a.gainStack, 100, base + rva(0x15ad1c8));
}

// Exercise actor boundary instructions only in a synthetic local test function.
static int visits=0;
static void countVisit(SafetyHookContext&){++visits;}
__declspec(naked) static int __cdecl testSite(float) {
    __asm {
        push ebp
        mov ebp,esp
        push ebx
        push esi
        lea ebx,a
        mov esi,ebx
        movss xmm0,dword ptr [ebp+8]
        cmp dword ptr [ebx+880h],4
        test dword ptr [esi+944h],40000000h
        cvttss2si eax,xmm0
        pop esi
        pop ebx
        pop ebp
        ret
    }
}
static void testHooks(){
    for(auto index:{0,2}){
        const auto& spec=sites[index];
        auto code=reinterpret_cast<unsigned char*>(&testSite);
        size_t offset=0;
        while(offset<40 && !matches(code+offset,spec.size,spec.digest))++offset;
        check(offset<40,"synthetic instruction located");
        auto hook=safetyhook::create_mid(code+offset,countVisit,SafetyHookMid::StartDisabled);
        visits=0;
        check(hook && hook.original_bytes().size()==spec.size && hook.enable().has_value() &&
              testSite(17.25f)==17 && visits==1 && hook.disable().has_value() &&
              testSite(15.25f)==15 && visits==1,"callback preserves result and uninstalls on fixture");
    }
}
// Model the two scratch stores using real 32-bit instructions in our
// fixture. The first argument is allowed to change, the next reload must
// still read the original value. No game code is executed.
static void changeArgument(SafetyHookContext& r){++visits;r.xmm0.f32[0]=3.f;}
__declspec(naked) static float __cdecl scalarSite(float) {
    __asm {
        push ebp
        mov ebp,esp
        sub esp,4
        movss xmm0,dword ptr [ebp+8]
        movss dword ptr [ebp-4],xmm0
        movss xmm0,dword ptr [ebp+8]
        sub esp,4
        movss dword ptr [esp],xmm0
        fld dword ptr [ebp+8]
        fadd dword ptr [ebp-4]
        fadd dword ptr [esp]
        mov esp,ebp
        pop ebp
        ret
    }
}
static void scalarHooks(){
    for(auto index:{1,3,4}){
        auto code=reinterpret_cast<unsigned char*>(&scalarSite);
        const auto& s=sites[index];size_t off=0;
        while(off<38 && !matches(code+off,s.size,s.digest)) ++off;
        check(off<38,"scalar store located");
        auto hook=safetyhook::create_mid(code+off,changeArgument,SafetyHookMid::StartDisabled);
        visits=0;
        check(hook && hook.original_bytes().size()==s.size && hook.enable().has_value() &&
               scalarSite(2.f)==7 && visits==1 && hook.disable().has_value() && scalarSite(2.f)==6,
               "only selected scalar argument changed and fixture restored");
    }
}
static void formulaTests(){
    bool valid=true;
    for(const auto hz:{60.,75.,120.,150.,163.,240.,300.,480.,500.,621.,900.,1000.}){
        const float d=float(1/hz);
        for(auto k:{15.,90.,180.,232.,300.,600.,1500.}){
            for(auto angle:{-150.,-65.,-12.,0.,2.,27.,105.}){
                auto r=native::springSeconds(d,k);
                const double expected=k*angle/60,actual=k*angle*r*r/d;
                valid&=r>=d && r<=1.f/60 && std::abs(actual-expected)<.000001*(1+std::abs(expected));
            }
        }
    }
    check(valid,"linear response at fixed relative angle for both directions, 60-1000 Hz and seven gains");
    valid=true;
    for(float d:{0.f,-.015f,.0008f,1.f/60,1.f/30,.05f,.2f})
        valid&=native::springSeconds(d,300)==d;
    for(double k:{0.,-10.,3601.,double(NAN),double(INFINITY)})
        valid&=native::springSeconds(.004f,k)==.004f;
    check(valid && std::isnan(native::springSeconds(NAN,300)),"long, invalid and stalled intervals do not supply extra turning");
    double sec=0,travel=0;
    for(int i=0;i<20000;++i){
        const float d=i%3==0?.002f:i%3==1?.00667f:.013f;
        const double h=native::springSeconds(d,180);
        sec+=d;travel+=h*h*180*65;
    }
    check(std::abs(travel/sec-195)<.0001,"20,000 mixed updates, fixed error and coefficient");
}


static void movementCase(float dt, bool active) {
    put(a.inner, 8, dt); put(a.outer, 8, dt);
    SafetyHookContext outer{}, inner{};
    outer.esi = U(a.p); outer.ebp = U(a.outer); inner.ebx = inner.ecx = U(a.m);
    inner.esi = U(a.data); inner.ebp = U(a.inner); inner.xmm0.f32[0] = dt;
    inner.xmm0.u32[1] = 0x98765432;
    const auto original = inner, actor = outer;
    auto expected = original;
    if (active) expected.xmm0.f32[0] = native::springSeconds(dt, 180);
    copy = a;
    beforeTick(outer);
    primaryTiming(inner);
    bool ok = !std::memcmp(&expected, &inner, sizeof inner);
    inner = original;
    primaryTiming(inner);
    ok &= !std::memcmp(&original, &inner, sizeof inner);
    secondaryTiming(inner);
    ok &= !std::memcmp(&expected, &inner, sizeof inner);
    inner = original;
    secondaryTiming(inner);
    afterTick(outer);
    ok &= !std::memcmp(&original, &inner, sizeof inner) &&
          !std::memcmp(&actor, &outer, sizeof outer) && !std::memcmp(&copy, &a, sizeof a) &&
          !pending.owner.actor;
    if (!ok) {
        std::printf("FAIL isolated movement, mode=%u dt=%g active=%u\n", unsigned(a.info[0x37c]), dt, unsigned(active));
        std::exit(1);
    }
}
static void movementTests() {
    for (unsigned char mode = 0; mode <= 10; ++mode) {
        setup(mode);
        for (const float d : {.001f, .002f, .0066667f, .0083333f, .016f, 1.f/60, 1.f/30, .05f})
            movementCase(d, true);
        put(a.ctrl, 0x584, .25f); movementCase(.006f, true);
        const Memory saved = a;
        put(a.p, 0, base + (mode >= 6 ? sam : spy)); movementCase(.006f, false);
        put(a.p, 0, base + spy + 4); movementCase(.006f, false);
        a = saved; a.p[0x4d] = 2; movementCase(.006f, false);
        a = saved; put(a.p, 0x5c, 0u); movementCase(.006f, false);
        a = saved; put(a.ctrl, 0x520, U(a.ctrl)); movementCase(.006f, false);
    }
    check(true, "modes 0 through 10 without network dependencies, steady 30 and 60 unchanged, both calls correct once at high FPS");
    check(true, "remote roles, missing local bit, mismatched controller, other classes including Merc excluded by exact allowlist");
    setup(11); movementCase(.004f, false);
    setup(255); movementCase(.004f, false);
    setup(7);
    for (float dt : {0.f, -.1f, .0009f, .051f, .2f, float(NAN), float(INFINITY)})
        movementCase(dt, false);
    const Memory saved = a;
    for (unsigned i = 0; i < 21; ++i) {
        a = saved; ready = true; testWindow = 1;
        switch (i) {
            case 0: ready = false; break;
            case 1: testWindow = 0; break;
            case 2: put(a.ctrl, 0x584, 1.1f); break;
            case 3: put(a.memory, 0x48, 0u); break;
            case 4: put(a.p, 0x6b4, 200.f); break;
            case 5: put(a.p, 0x1744, 0.f); break;
            case 6: put(a.p, 0x17a0, 1.f); break;
            case 7: put(a.p, 0x1740, 1.f); break;
            case 8: put(a.ctrl, 0x578, 0.f); put(a.ctrl, 0x57c, 0.f); break;
            case 9: put(a.m, 0x880, 3u); break;
            case 10: put(a.m, 0x888, 5u); break;
            case 11: put(a.m, 0x48, U(0)); break;
            case 12: a.data[0] = 2; break;
            case 13: put(a.m, 0x458, 0.f); break;
            case 14: put(a.m, 0x458, INFINITY); break;
            case 15: put(a.m, 0x450, NAN); break;
            case 16: put(a.p, 0x938, U(1)); break;
            case 17: put(a.p, 0x144, U(0)); break;
            case 18: put(a.memory, 0x28, U(0)); break;
            case 19: put(a.ctrl, 0x584, 0.f); break;
            case 20: put(a.p, 0x1744, INFINITY); break;
        }
        movementCase(.004f, false);
    }
    check(true, "disabled, background, non-sprint, released stick, unknown mode, invalid references, timing, controls and gains left untouched");
}

static void transitions(){
    for (unsigned stage = 0; stage <= 1; ++stage) {
        for (unsigned test = 0; test < (stage ? 21u : 15u); ++test) {
            setup(7);
            constexpr float d = .004f;
            put(a.inner, 8, d); put(a.outer, 8, d);
            SafetyHookContext outer{}, r{};
            outer.esi = U(a.p); outer.ebp = U(a.outer);
            r.ebx = r.ecx = U(a.m); r.esi = U(a.data); r.ebp = U(a.inner);
            r.xmm0.f32[0] = d;
            beforeTick(outer);
            if (stage) {
                primaryTiming(r);
                if (r.xmm0.f32[0] != native::springSeconds(d, 180)) std::exit(1);
                r.xmm0.f32[0] = d;
            }
            static Memory other;
            other = a;
            switch (test) {
                case 0: a.info[0x37c] = 6; break;
                case 1: put(a.p, 0x938, U(other.ctrl)); break;
                case 2: put(a.p, 0x144, U(other.world)); break;
                case 3: put(a.world, 0x6d0, U(other.info)); break;
                case 4: put(a.p, 0x93c, U(other.memory)); break;
                case 5: testWindow = 0; break;
                case 6: testWindow = 2; break;
                case 7: a.p[0x4d] = 2; break;
                case 8: r.xmm0.f32[0] = d*2; break;
                case 9: put(a.inner, 8, d*2); break;
                case 10: r.ecx = 0; break;
                case 11: r.ebp += 4; break;
                case 12: r.esi += 4; break;
                case 13: put(a.p, 0x1744, 0.f); break;
                case 14: afterTick(outer); break;
                case 15: put(a.m, 0x100, 0x200000u); break;
                case 16: put(a.m, 0x46c, 0.f); break;
                case 17: put(a.m, 0x47c, 3601.f); break;
                case 18: put(a.data, 0x54, NAN); break;
                case 19: put(a.m, 0x474, INFINITY); break;
                case 20: put(a.data, 0x38, NAN); break;
            }
            const auto expected = r;
            copy = a;
            if (stage) secondaryTiming(r); else primaryTiming(r);
            if (std::memcmp(&expected, &r, sizeof r) || std::memcmp(&a, &copy, sizeof a)) {
                std::printf("FAIL transition stage=%u case=%u\n", stage, test); std::exit(1);
            }
        }
    }
    check(true, "mid-tick focus, mode, world, controller, role, input, reset, frame, gain, invalid secondary or ended tick rejected");
}

static void historyTests(){
    // Closed-loop velocity data is synthetic. Supply the same constant-radius
    // circle in both directions and test the real callback against an
    // independent 36-vector 60 Hz reference, including ring wraparound.
    constexpr double deg=57.29577951308232;
    for(unsigned char mode=0;mode<=10;++mode)for(int hz:{30,60,120,150,240,500,625}){
        setup(mode);
        const bool isSpy=mode>=6;
        const auto dt=1.f/hz;
        put(a.inner,8,dt);put(a.outer,8,dt);
        SafetyHookContext outer{},g{};
        outer.esi=U(a.p);outer.ebp=U(a.outer);
        g.esi=U(a.m);g.ebx=U(a.store);g.edi=U(a.data);g.ebp=U(a.gainStack+96);
        auto ring=a.store+0x4b8;
        bool valid=true;
        unsigned changed=0;
        auto vec=[=](double t){const double turn=(isSpy?-320.:320.)*t/deg;
            return native::Vector{460*std::cos(turn),460*std::sin(turn)};};
        for(unsigned n=0;n<unsigned(2*hz);++n){
            unsigned slot=35-n%36;
            const auto time=double(n)*dt;
            const auto v=vec(time);
            put(ring,12*slot,float(v.x));put(ring,12*slot+4,float(v.y));
            put(ring,0x1b0+4*slot,float(time));put(ring,0x240,(slot+35)%36);
            native::Vector actual{},reference{};
            const unsigned size=std::min(36u,n+1);
            for(unsigned j=0;j<size;++j){
                const auto r=vec(time-j*double(dt)),q=vec(time-j/60.);
                actual.x+=r.x/size;actual.y+=r.y/size;
                reference.x+=q.x/size;reference.y+=q.y/size;
            }
            put(a.gainStack,96-0x3c,float(actual.x));put(a.gainStack,96-0x38,float(actual.y));
            g.xmm0.f32[0]=float(native::length(actual));
            auto expected=g;copy=a;
            beforeTick(outer);onHistory(g);
            if(expected.xmm0.f32[0]!=g.xmm0.f32[0]) ++changed;
            if(hz>60 && time>.60){
                valid&=std::abs(g.xmm0.f32[0]-native::length(reference))<.12;
                valid&=expected.xmm0.f32[0]!=g.xmm0.f32[0] && history.size()>=36;
            }
            if(hz>60) expected.xmm0.f32[0]=g.xmm0.f32[0];
            valid&=!memcmp(&expected,&g,sizeof g) && !memcmp(&a,&copy,sizeof a);
        }
        if(!valid || (hz<=60 && changed)){
            printf("FAIL resampling role=%u rate=%d changed=%u last=%.2f\n",
                   unsigned(mode),hz,changed,g.xmm0.f32[0]);exit(1);
        }
        if(hz==625){
            a.p[0x4d]=2;
            const auto expected=g;
            onHistory(g);
            if(history.size() || memcmp(&expected,&g,sizeof g))std::exit(1);
        }
    }
    check(true,"velocity resampling across all 11 modes, 30 through 625 Hz, native 30/60 and both turn directions");
    check(true,"remote transition clears history and leaves native velocity ring unchanged");
    native::History localRing;
    native::Identity id{1,2,3,4,7,8};
    for(unsigned i=0;i<50;++i) localRing.push(id,35-i%36,i*.005,.005,{400.,0.});
    native::Vector out{};double covered{};
    check(!localRing.resample({1.,2.},out,covered),"unmatched native average left alone");
    check(localRing.resample({400.,0.},out,covered) && out.x==400. && out.y==0. &&
          std::abs(covered-.245)<1e-5,"straight movement and partial history");
    localRing.push(id,0,.25,.005,{20.,20.});
    check(localRing.size()==1,"dropped native history writes reset history");
    id.session=99;localRing.push(id,35,.255,.005,{20.,10.});
    check(localRing.size()==1,"changed world resets history");
    localRing.push(id,34,.26,.005,{20.,10.});++id.focus;
    localRing.push(id,33,.265,.005,{20.,10.});
    check(localRing.size()==1,"foreground window change resets history");
    localRing.push(id,32,.27,.005,{20.,10.});localRing.push(id,31,.8,.005,{20.,10.});
    check(localRing.size()==1,"interrupted game time resets history");
    check(!localRing.push(id,30,.805,.005,{NAN,0.}) && !localRing.size(),"invalid velocity resets history");
}

int wmain(int argc,wchar_t** argv) {
    check(argc == 2 && hashOK(argv[1]), "Steam DX11 build 2425 executable SHA-256");
    HANDLE f = CreateFileW(argv[1],GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    HANDLE image = CreateFileMappingW(f,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr);
    auto mem = MapViewOfFile(image,FILE_MAP_READ,0,0,0);
    check(mem && layout(U(mem)),"five local sites, class slots, cascaded springs and history in read-only image");
    for(const auto& site : sites) {
        unsigned char sample[10]{};
        check(site.size<=sizeof sample, "fixture can hold the region");
        std::memcpy(sample, static_cast<const unsigned char*>(mem)+site.offset, site.size);
        sample[0]^=1;
        check(!matches(sample,site.size,site.digest), "reject a changed site");
    }
    UnmapViewOfFile(mem); CloseHandle(image); CloseHandle(f);
    gateTests();
    testHooks();
    scalarHooks();
    formulaTests();
    movementTests();
    transitions();
    historyTests();
    return 0;
}
