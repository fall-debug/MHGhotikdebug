#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

// ==========================================
// 1. STATUS FITUR & KONFIGURASI INI
// ==========================================
bool bShowMenu     = true;
bool bGodMode      = false;
bool bInfAmmo      = false;
bool bFirstPerson  = false;
bool bNoFilter     = false;
bool bDisableAI    = false;
bool bInfStamina   = false;
bool bSuperSpeed   = false;
bool bAlwaysShadow = false;
bool bFreeCam      = false;
bool bSpawnWeapon  = false;

int cfgToggleKey = VK_F1, cfgPosX = 35, cfgPosY = 25, cfgWidth = 440, cfgHeight = 490;
int cfgLoadDelay = 5000;
int selectedIndex = 0;
const int totalItems = 10;

// Alamat memori kustom yang bisa diatur lewat MHGhotikdebug_v0.01.ini
// Alamat memori default Manhunt 2 PC (Versi OldGamesDownload / Retail Uncut)
uintptr_t addrGodMode      = 0x007894A8;
uintptr_t addrInfAmmo      = 0x0053B7D0;
uintptr_t addrInfStamina   = 0x00789494; // Base Player Pointer
uintptr_t addrSuperSpeed   = 0x00789494; // Base Player Pointer
uintptr_t addrDisableAI    = 0x007A1210;
uintptr_t addrAlwaysShadow = 0x007894B4;
uintptr_t addrFirstPerson  = 0x00789520;
uintptr_t addrNoFilter     = 0x0079E85C;


struct CrimsonItem { const wchar_t* name; bool* active; };
CrimsonItem items[totalItems] = {
    { L"GOD MODE // IMMORTAL",      &bGodMode },
    { L"INFINITE AMMO // VOID",     &bInfAmmo },
    { L"INFINITE STAMINA // RUSH",  &bInfStamina },
    { L"SUPER SPEED // PHANTOM",    &bSuperSpeed },
    { L"DISABLE AI // FREEZE",      &bDisableAI },
    { L"ALWAYS SHADOW // UNSEEN",   &bAlwaysShadow },
    { L"WEAPON SPAWNER // ARSENAL", &bSpawnWeapon },
    { L"FIRST PERSON // EYE",       &bFirstPerson },
    { L"FREE CAM // NOCLIP",        &bFreeCam },
    { L"NO FILTER // UNCENSORED",   &bNoFilter }
};

struct Vertex2D {
    float x, y, z, rhw;
    D3DCOLOR color;
};
#define D3DFVF_VERTEX2D (D3DFVF_XYZRHW | D3DFVF_DIFFUSE)

// ==========================================
// 2. LOGGING, INI LOADER & MEMORY PATCHER
// ==========================================
void WriteLog(const char* msg) {
    FILE* f = nullptr;
    fopen_s(&f, "MHGhotikdebug_v0.01.log", "a");
    if (f) { fprintf(f, "[MHGhotikdebug_v0.01] %s\n", msg); fclose(f); }
}

uintptr_t ParseHexINI(const char* section, const char* key, const char* path) {
    char buf[64] = { 0 };
    GetPrivateProfileStringA(section, key, "0x0", buf, sizeof(buf), path);
    return (uintptr_t)strtoul(buf, nullptr, 16);
}

void LoadConfigINI(HMODULE hMod) {
    char path[MAX_PATH];
    GetModuleFileNameA(hMod, path, MAX_PATH);
    char* dot = strrchr(path, '.');
    if (dot) strcpy_s(dot, 5, ".ini");

    cfgToggleKey  = GetPrivateProfileIntA("Menu", "ToggleKey", VK_F1, path);
    bShowMenu     = GetPrivateProfileIntA("Menu", "StartOpen", 1, path) != 0;
    cfgPosX       = GetPrivateProfileIntA("Menu", "PosX", 35, path);
    cfgPosY       = GetPrivateProfileIntA("Menu", "PosY", 25, path);
    cfgWidth      = GetPrivateProfileIntA("Menu", "Width", 440, path);
    cfgHeight     = GetPrivateProfileIntA("Menu", "Height", 490, path);
    cfgLoadDelay  = GetPrivateProfileIntA("Menu", "LoadDelayMs", 5000, path);

    bGodMode      = GetPrivateProfileIntA("Defaults", "GodMode", 0, path) != 0;
    bInfAmmo      = GetPrivateProfileIntA("Defaults", "InfiniteAmmo", 0, path) != 0;
    bInfStamina   = GetPrivateProfileIntA("Defaults", "InfiniteStamina", 0, path) != 0;
    bSuperSpeed   = GetPrivateProfileIntA("Defaults", "SuperSpeed", 0, path) != 0;
    bDisableAI    = GetPrivateProfileIntA("Defaults", "DisableAI", 0, path) != 0;
    bAlwaysShadow = GetPrivateProfileIntA("Defaults", "AlwaysShadow", 0, path) != 0;
    bFirstPerson  = GetPrivateProfileIntA("Defaults", "FirstPerson", 0, path) != 0;
    bNoFilter     = GetPrivateProfileIntA("Defaults", "NoFilter", 0, path) != 0;

    addrGodMode      = ParseHexINI("Offsets", "GodModeAddr", path);
    addrInfAmmo      = ParseHexINI("Offsets", "InfAmmoAddr", path);
    addrInfStamina   = ParseHexINI("Offsets", "InfStaminaAddr", path);
    addrSuperSpeed   = ParseHexINI("Offsets", "SuperSpeedAddr", path);
    addrDisableAI    = ParseHexINI("Offsets", "DisableAIAddr", path);
    addrAlwaysShadow = ParseHexINI("Offsets", "AlwaysShadowAddr", path);
    addrFirstPerson  = ParseHexINI("Offsets", "FirstPersonAddr", path);
    addrNoFilter     = ParseHexINI("Offsets", "NoFilterAddr", path);

    WriteLog("Konfigurasi MHGhotikdebug_v0.01.ini dimuat.");
}

bool IsValidAddress(uintptr_t addr) {
    if (addr < 0x00400000 || addr > 0x7FFE0000) return false;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((LPCVOID)addr, &mbi, sizeof(mbi)) == 0) return false;
    return (mbi.State == MEM_COMMIT) && !(mbi.Protect & PAGE_NOACCESS) && !(mbi.Protect & PAGE_GUARD);
}

void SafeWriteBytes(uintptr_t addr, const BYTE* data, size_t size) {
    if (!IsValidAddress(addr)) return;
    DWORD oldProtect;
    if (VirtualProtect((void*)addr, size, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        memcpy((void*)addr, data, size);
        VirtualProtect((void*)addr, size, oldProtect, &oldProtect);
    }
}

void SafeWriteFloat(uintptr_t addr, float val) {
    if (!IsValidAddress(addr)) return;
    DWORD oldProtect;
    if (VirtualProtect((void*)addr, sizeof(float), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        *(float*)addr = val;
        VirtualProtect((void*)addr, sizeof(float), oldProtect, &oldProtect);
    }
}

void SafeWriteByte(uintptr_t addr, BYTE val) {
    if (!IsValidAddress(addr)) return;
    DWORD oldProtect;
    if (VirtualProtect((void*)addr, 1, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        *(BYTE*)addr = val;
        VirtualProtect((void*)addr, 1, oldProtect, &oldProtect);
    }
}

// ==========================================
// 3. ENGINE RENDER UI CRIMSON GRIMOIRE + PENTAGRAM
// ==========================================
void DrawBox(LPDIRECT3DDEVICE9 dev, int x, int y, int w, int h, D3DCOLOR col) {
    D3DRECT r = { x, y, x + w, y + h };
    dev->Clear(1, &r, D3DCLEAR_TARGET, col, 0.0f, 0);
}

void DrawBorder(LPDIRECT3DDEVICE9 dev, int x, int y, int w, int h, D3DCOLOR col) {
    DrawBox(dev, x, y, w, 1, col);
    DrawBox(dev, x, y + h - 1, w, 1, col);
    DrawBox(dev, x, y, 1, h, col);
    DrawBox(dev, x + w - 1, y, 1, h, col);
}

void DrawLine(LPDIRECT3DDEVICE9 dev, float x1, float y1, float x2, float y2, D3DCOLOR col) {
    Vertex2D v[2] = {
        { x1, y1, 0.0f, 1.0f, col },
        { x2, y2, 0.0f, 1.0f, col }
    };
    dev->SetFVF(D3DFVF_VERTEX2D);
    dev->SetTexture(0, nullptr);
    dev->DrawPrimitiveUP(D3DPT_LINELIST, 1, v, sizeof(Vertex2D));
}

void DrawSpinningPentagram(LPDIRECT3DDEVICE9 dev, float cx, float cy, float radius, float angleOffset, D3DCOLOR col) {
    const float PI = 3.14159265f;
    const int segs = 36;
    for (int i = 0; i < segs; i++) {
        float a1 = angleOffset + (2.0f * PI * i) / segs;
        float a2 = angleOffset + (2.0f * PI * (i + 1)) / segs;
        DrawLine(dev, cx + cosf(a1) * radius, cy + sinf(a1) * radius,
                      cx + cosf(a2) * radius, cy + sinf(a2) * radius, col);
    }
    float px[5], py[5];
    for (int i = 0; i < 5; i++) {
        float a = angleOffset + (PI / 2.0f) + (2.0f * PI * i) / 5.0f;
        px[i] = cx + cosf(a) * radius;
        py[i] = cy + sinf(a) * radius;
    }
    int order[6] = { 0, 2, 4, 1, 3, 0 };
    for (int i = 0; i < 5; i++) {
        DrawLine(dev, px[order[i]], py[order[i]], px[order[i + 1]], py[order[i + 1]], col);
    }
}

void DrawBloodDropPointer(LPDIRECT3DDEVICE9 dev, int x, int y, D3DCOLOR col) {
    DrawBox(dev, x + 5, y,      2, 2, col);
    DrawBox(dev, x + 4, y + 2,  4, 3, col);
    DrawBox(dev, x + 3, y + 5,  6, 3, col);
    DrawBox(dev, x + 2, y + 8,  8, 3, col);
    DrawBox(dev, x + 3, y + 11, 6, 2, col);
}

void RenderCrimsonGrimoireUI(LPDIRECT3DDEVICE9 dev) {
    if ((GetAsyncKeyState(cfgToggleKey) & 1) || (GetAsyncKeyState(VK_INSERT) & 1)) bShowMenu = !bShowMenu;
    if (!bShowMenu) return;

    if (GetAsyncKeyState(VK_UP) & 1)     selectedIndex = (selectedIndex - 1 + totalItems) % totalItems;
    if (GetAsyncKeyState(VK_DOWN) & 1)   selectedIndex = (selectedIndex + 1) % totalItems;
    if (GetAsyncKeyState(VK_RETURN) & 1) *items[selectedIndex].active = !(*items[selectedIndex].active);

    int x = cfgPosX, y = cfgPosY, w = cfgWidth, h = cfgHeight;
    int rowStep = 39;

    // Deteksi sentuhan layar / klik mouse di HP
    if (GetAsyncKeyState(VK_LBUTTON) & 1) {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(GetForegroundWindow(), &pt);
        for (int i = 0; i < totalItems; i++) {
            int ry = y + 56 + (i * rowStep);
            if (pt.x >= x + 16 && pt.x <= x + w - 16 && pt.y >= ry && pt.y <= ry + 32) {
                selectedIndex = i;
                *items[i].active = !(*items[i].active);
            }
        }
        if (pt.x >= x + w - 32 && pt.x <= x + w - 8 && pt.y >= y + 8 && pt.y <= y + 30) bShowMenu = false;
    }

    D3DCOLOR bgDeepBlood = D3DCOLOR_ARGB(245, 22, 3, 5);
    D3DCOLOR bgRowDark   = D3DCOLOR_ARGB(195, 38, 6, 9);
    D3DCOLOR bloodBright = D3DCOLOR_ARGB(255, 210, 18, 18);
    D3DCOLOR bloodEdge   = D3DCOLOR_ARGB(255, 135, 10, 12);
    D3DCOLOR activeRow   = D3DCOLOR_ARGB(215, 95, 10, 12);

    // 1. Background Merah Darah Pekat & Bingkai Ganda
    DrawBox(dev, x, y, w, h, bgDeepBlood);
    DrawBorder(dev, x, y, w, h, bloodBright);
    DrawBorder(dev, x + 4, y + 4, w - 8, h - 8, bloodEdge);

    // 2. Efek Lelehan Darah di bawah garis header
    DrawBox(dev, x + 12, y + 42, w - 24, 2, bloodBright);
    DrawBox(dev, x + 28,  y + 44, 3, 11, bloodBright);
    DrawBox(dev, x + 34,  y + 44, 2, 6,  bloodBright);
    DrawBox(dev, x + 210, y + 44, 3, 13, bloodBright);
    DrawBox(dev, x + w - 45, y + 44, 3, 9, bloodBright);

    // 3. Pentagram Vektor Berputar di Belakang
    float rotAngle = (float)(GetTickCount64() % 36000) * (3.14159f / 18000.0f);
    DrawSpinningPentagram(dev, x + (w * 0.5f), y + (h * 0.54f), 145.0f, rotAngle, D3DCOLOR_ARGB(135, 180, 15, 15));

    // 4. Baris Fitur & Penunjuk Tetesan Darah
    for (int i = 0; i < totalItems; i++) {
        int ry = y + 56 + (i * rowStep);
        bool isAct = *items[i].active;
        DrawBox(dev, x + 18, ry, w - 36, 32, isAct ? activeRow : bgRowDark);
        DrawBorder(dev, x + 18, ry, w - 36, 32, (selectedIndex == i) ? bloodBright : bloodEdge);

        if (selectedIndex == i) {
            DrawBloodDropPointer(dev, x + 25, ry + 9, bloodBright);
        }
    }

    DrawBox(dev, x + 12, y + h - 26, w - 24, 1, bloodEdge);

    // 5. Render Teks Gothik
    IDirect3DSurface9* bb = nullptr;
    if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) {
        HDC hdc = nullptr;
        if (SUCCEEDED(bb->GetDC(&hdc))) {
            HFONT fTitle = CreateFontW(18, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Old English Text MT");
            HFONT fItem  = CreateFontW(14, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI Symbol");
            HFONT fSub   = CreateFontW(12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Courier New");
            HFONT oldF   = (HFONT)SelectObject(hdc, fTitle);
            SetBkMode(hdc, TRANSPARENT);

            SetTextColor(hdc, RGB(235, 30, 30));
            const wchar_t* hdr = L"\u26E7  MHGhotikdebug v0.01  \u26E7";
            TextOutW(hdc, x + 108, y + 12, hdr, (int)wcslen(hdr));

            SelectObject(hdc, fItem);
            SetTextColor(hdc, RGB(220, 40, 40));
            TextOutW(hdc, x + w - 24, y + 11, L"\u2715", 1);

            for (int i = 0; i < totalItems; i++) {
                int ry = y + 56 + (i * rowStep);
                bool isAct = *items[i].active;

                SetTextColor(hdc, (selectedIndex == i) ? RGB(255, 225, 225) : RGB(200, 150, 150));
                TextOutW(hdc, x + 46, ry + 7, items[i].name, (int)wcslen(items[i].name));

                const wchar_t* st = isAct ? L"[ \u26E7 ON ]" : L"[ OFF ]";
                SetTextColor(hdc, isAct ? RGB(255, 45, 45) : RGB(130, 70, 70));
                TextOutW(hdc, x + w - 95, ry + 7, st, (int)wcslen(st));
            }

            SelectObject(hdc, fSub);
            SetTextColor(hdc, RGB(170, 90, 90));
            const wchar_t* ftr = L"\u2E38 TAP / ENTER: INVOKE   F1: SEAL GRIMOIRE \u2E38";
            TextOutW(hdc, x + 52, y + h - 20, ftr, (int)wcslen(ftr));

            SelectObject(hdc, oldF);
            DeleteObject(fTitle);
            DeleteObject(fItem);
            DeleteObject(fSub);
            bb->ReleaseDC(hdc);
        }
        bb->Release();
    }
}

// ==========================================
// 4. DIRECTX 9 ENDSCENT HOOK & MEMORY LOOP
// ==========================================
typedef HRESULT(APIENTRY* EndScene_t)(LPDIRECT3DDEVICE9);
EndScene_t oEndScene = nullptr;
BYTE origBytes[5] = { 0 };

HRESULT APIENTRY hkEndScene(LPDIRECT3DDEVICE9 dev) {
    DWORD old;
    VirtualProtect((void*)oEndScene, 5, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void*)oEndScene, origBytes, 5);
    VirtualProtect((void*)oEndScene, 5, old, &old);

    RenderCrimsonGrimoireUI(dev);
    HRESULT res = oEndScene(dev);

    VirtualProtect((void*)oEndScene, 5, PAGE_EXECUTE_READWRITE, &old);
    *(BYTE*)oEndScene = 0xE9;
    *(DWORD*)((BYTE*)oEndScene + 1) = (DWORD)hkEndScene - (DWORD)oEndScene - 5;
    VirtualProtect((void*)oEndScene, 5, old, &old);
    return res;
}

 void ApplyMemoryPatches() {
    // 1. GOD MODE // IMMORTAL
    if (addrGodMode) {
        SafeWriteByte(addrGodMode, bGodMode ? 1 : 0);
    }

    // 2. INFINITE AMMO // VOID
    static bool ammoPatched = false;
    if (addrInfAmmo) {
        if (bInfAmmo && !ammoPatched) {
            BYTE nop3[3] = { 0x90, 0x90, 0x90 };
            SafeWriteBytes(addrInfAmmo, nop3, 3);
            ammoPatched = true;
        } else if (!bInfAmmo && ammoPatched) {
            BYTE orig3[3] = { 0xFF, 0x4E, 0x10 };
            SafeWriteBytes(addrInfAmmo, orig3, 3);
            ammoPatched = false;
        }
    }

    // 3. INFINITE STAMINA & SUPER SPEED (Lewat Player Entity Pointer)
    if (addrInfStamina) {
        uintptr_t playerPtr = *(uintptr_t*)addrInfStamina;
        if (playerPtr != 0) {
            if (bInfStamina) {
                SafeWriteFloat(playerPtr + 0x14C, 100.0f);
            }
            SafeWriteFloat(playerPtr + 0x190, bSuperSpeed ? 2.0f : 1.0f);
        }
    }

    // 4. DISABLE AI // FREEZE
    if (addrDisableAI) {
        SafeWriteByte(addrDisableAI, bDisableAI ? 1 : 0);
    }

    // 5. ALWAYS SHADOW // UNSEEN
    if (addrAlwaysShadow) {
        SafeWriteByte(addrAlwaysShadow, bAlwaysShadow ? 1 : 0);
    }

    // 6. FIRST PERSON // EYE
    if (addrFirstPerson) {
        SafeWriteByte(addrFirstPerson, bFirstPerson ? 1 : 0);
    }

    // 7. NO FILTER // UNCENSORED
    if (addrNoFilter) {
        SafeWriteByte(addrNoFilter, bNoFilter ? 0 : 1);
    }
}


DWORD WINAPI MainThread(LPVOID lpParam) {
    WriteLog("MHGhotikdebug_v0.01 (10 Features + Memory Patcher) Loaded.");
    LoadConfigINI((HMODULE)lpParam);

    // Tunggu sesuai LoadDelayMs dari INI (default 5000ms agar aman di GameHub HP)
    Sleep(cfgLoadDelay);

    while (!GetModuleHandleA("d3d9.dll")) Sleep(100);
    IDirect3D9* pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    if (!pD3D) {
        WriteLog("ERROR: Direct3DCreate9 gagal.");
        return 0;
    }

    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow = GetForegroundWindow();

    IDirect3DDevice9* dummy = nullptr;
    if (SUCCEEDED(pD3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, pp.hDeviceWindow, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dummy))) {
        void** vt = *reinterpret_cast<void***>(dummy);
        oEndScene = (EndScene_t)vt[42];
        dummy->Release();
        WriteLog("VTable EndScene [42] berhasil ditemukan.");
    } else {
        WriteLog("ERROR: CreateDevice dummy gagal.");
    }
    pD3D->Release();

    if (oEndScene) {
        DWORD old;
        VirtualProtect((void*)oEndScene, 5, PAGE_EXECUTE_READWRITE, &old);
        memcpy(origBytes, (void*)oEndScene, 5);
        *(BYTE*)oEndScene = 0xE9;
        *(DWORD*)((BYTE*)oEndScene + 1) = (DWORD)hkEndScene - (DWORD)oEndScene - 5;
        VirtualProtect((void*)oEndScene, 5, old, &old);
        WriteLog("Hook EndScene aktif.");
    }

    while (true) {
        ApplyMemoryPatches();
        Sleep(50);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hMod);
        CreateThread(nullptr, 0, MainThread, hMod, 0, nullptr);
    }
    return TRUE;
}
