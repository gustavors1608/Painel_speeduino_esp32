// Simulador: janela no Windows usando só a API do sistema (GDI), sem bibliotecas extras.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <deque>
#include <cstdio>
#include <cstdlib>
#include "sim_plataforma.h"
#include "speeduino_fake.h"

static HWND janela = nullptr;
static std::deque<int> teclas;
static const int LARGURA_PAINEL = 340;
static int cw = 0, ch = 0;
static const uint32_t* ultimo_canvas = nullptr;
static std::vector<std::string> ultimo_painel;
static HFONT fonte = nullptr, fonte_negrito = nullptr;

static void desenhar(HDC dc) {
  RECT r; GetClientRect(janela, &r);
  HDC mem = CreateCompatibleDC(dc);
  HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
  HGDIOBJ antigo = SelectObject(mem, bmp);
  HBRUSH fundo = CreateSolidBrush(RGB(0x20, 0x22, 0x26));
  FillRect(mem, &r, fundo);
  DeleteObject(fundo);
  if (ultimo_canvas) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetDIBitsToDevice(mem, 0, 0, cw, ch, 0, 0, 0, ch, ultimo_canvas, &bi, DIB_RGB_COLORS);
  }
  SetBkMode(mem, TRANSPARENT);
  int y = 16;
  for (size_t i = 0; i < ultimo_painel.size(); i++) {
    const std::string& l = ultimo_painel[i];
    bool titulo = (i == 0 || l == "TECLAS" || l.rfind("FALHAS", 0) == 0);
    SelectObject(mem, titulo ? fonte_negrito : fonte);
    SetTextColor(mem, titulo ? RGB(255, 200, 60) : RGB(220, 220, 220));
    TextOutA(mem, cw + 8, y, l.c_str(), (int)l.size());
    y += l.empty() ? 6 : 19;
  }
  BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
  SelectObject(mem, antigo);
  DeleteObject(bmp);
  DeleteDC(mem);
}

// Reinicia o simulador inteiro (como desligar e ligar a chave): abre uma cópia nova no mesmo lugar e fecha esta
static void reiniciar_esp(HWND h) {
  RECT r; GetWindowRect(h, &r);
  char pos[32]; snprintf(pos, sizeof pos, "%ld,%ld", (long)r.left, (long)r.top);
  SetEnvironmentVariableA("SIM_POS_JANELA", pos);
  STARTUPINFOA si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {};
  if (CreateProcessA(nullptr, GetCommandLineA(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    DestroyWindow(h);
  }
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); desenhar(dc); EndPaint(h, &ps); return 0; }
    case WM_KEYDOWN:
      if (w >= '0' && w <= '9') { teclas.push_back(TECLA_F0 + (int)(w - '0')); return 0; }
      if (w >= VK_NUMPAD0 && w <= VK_NUMPAD9) { teclas.push_back(TECLA_F0 + (int)(w - VK_NUMPAD0)); return 0; }
      switch (w) {
        case VK_SPACE: teclas.push_back(TECLA_ESPACO); break;
        case VK_UP: teclas.push_back(TECLA_CIMA); break;
        case VK_DOWN: teclas.push_back(TECLA_BAIXO); break;
        case VK_LEFT: teclas.push_back(TECLA_ESQ); break;
        case VK_RIGHT: teclas.push_back(TECLA_DIR); break;
        case 'M': teclas.push_back(TECLA_M); break;
        case 'S': teclas.push_back(TECLA_S); break;
        case 'E': teclas.push_back(TECLA_E); break;
        case 'R': teclas.push_back(TECLA_R); break;
        case 'T': teclas.push_back(TECLA_T); break;
        case 'O': teclas.push_back(TECLA_O); break;
        case 'X': teclas.push_back(TECLA_X); break;
        case 'L': teclas.push_back(TECLA_L); break;
        case 'P': case VK_F12: teclas.push_back(100); break;
        case 'V': teclas.push_back(101); break;                  // velocidade do ESP32 liga/desliga
        case 'I': case VK_F5: reiniciar_esp(h); break;   // desliga e liga a chave: reinicia o ESP32 do zero
        case VK_ESCAPE: DestroyWindow(h); break;
      }
      return 0;
  }
  return DefWindowProcA(h, msg, w, l);
}

bool plat_iniciar(int largura, int altura, const OpcoesSim&) {
  // Sem isto o Windows (escala de 125%/150%) estica a janela e borra a imagem
  SetProcessDPIAware();
  timeBeginPeriod(1);
  cw = largura; ch = altura;
  HINSTANCE inst = GetModuleHandleA(nullptr);
  WNDCLASSA wc = {};
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.lpszClassName = "SimPainelBrasilia";
  RegisterClassA(&wc);
  DWORD estilo = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r = {0, 0, largura + LARGURA_PAINEL, altura};
  AdjustWindowRect(&r, estilo, FALSE);
  int px = CW_USEDEFAULT, py = CW_USEDEFAULT;
  if (const char* pos = getenv("SIM_POS_JANELA")) { long a, b; if (sscanf(pos, "%ld,%ld", &a, &b) == 2) { px = (int)a; py = (int)b; } }
  janela = CreateWindowA("SimPainelBrasilia", "Simulador - Painel Brasilia (ILI9488 480x320)", estilo,
                         px, py, r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
  if (!janela) return false;
  fonte = CreateFontA(17, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
  fonte_negrito = CreateFontA(17, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
  ShowWindow(janela, SW_SHOW);
  UpdateWindow(janela);
  return true;
}

bool plat_processar_eventos() {
  MSG m;
  while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) {
    if (m.message == WM_QUIT) return false;
    TranslateMessage(&m);
    DispatchMessageA(&m);
  }
  return true;
}

void plat_apresentar(const uint32_t* canvas, int, int, const std::vector<std::string>& painel) {
  ultimo_canvas = canvas;
  ultimo_painel = painel;
  HDC dc = GetDC(janela);
  desenhar(dc);
  ReleaseDC(janela, dc);
}

int plat_proxima_tecla() {
  if (teclas.empty()) return 0;
  int k = teclas.front(); teclas.pop_front(); return k;
}

void plat_dormir_ms(int ms) { Sleep(ms); }
#endif
