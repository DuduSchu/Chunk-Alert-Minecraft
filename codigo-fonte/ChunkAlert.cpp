// Chunk Alert: avisa quando a render distance do Minecraft passa do limite.
//
// O que ele faz: le o arquivo options.txt do Minecraft e desenha um aviso por cima do jogo.
// O que ele NAO faz: nao altera o jogo, nao acessa a internet, nao pede administrador.
#define NOMINMAX
#include <windows.h>
#include <objidl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

using namespace Gdiplus;

// ---------- Ajustes ----------
static int g_limit = 16;               // o aviso aparece ACIMA deste valor
static const int DEFAULT_TRANSPARENCY = 30; // 30% de transparencia = 70% de opacidade
static const int MAX_TRANSPARENCY = 50;     // mais que isso deixaria o aviso dificil de ler
static const float SIZE_FACTOR = 3;    // tamanho do aviso: 3 = triplo do desenho base
static const int PANEL_W = 168;        // desenho base, antes de multiplicar por SIZE_FACTOR
static const int PANEL_H = 38;
static const int PANEL_MARGIN = 8;
static const DWORD GROW_MS = 1200;     // tempo da animacao do grafico, uma vez so

static const DWORD PREVIEW_MS = 4000;  // duracao do exemplo ao mudar um ajuste

static const DWORD CLOSE_AFTER_MS = 10000;      // espera depois que o jogo e o launcher fecham
static const DWORD GIVE_UP_MS = 10 * 60 * 1000; // desiste se o Minecraft nunca abrir

// Lugares possiveis: h e v vao de 0 (esquerda/topo) a 2 (direita/base), 1 = centro
struct Position { const wchar_t* name; int h; int v; };
static const Position POSITIONS[] = {
	{L"Topo, centro (padr\u00E3o)", 1, 0},
	{L"Topo, esquerda (cobre o F3)", 0, 0},
	{L"Topo, direita (cobre o F3)", 2, 0},
	{L"Meio, esquerda", 0, 1},
	{L"Meio, direita", 2, 1},
	{L"Base, esquerda (cobre o chat)", 0, 2},
	{L"Base, direita", 2, 2},
};
static const int POSITION_COUNT = ARRAYSIZE(POSITIONS);

static const wchar_t* APP_NAME = L"Chunk Alert";
static const wchar_t* RUN_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* SETTINGS_KEY = L"Software\\ChunkAlert";
static const UINT WM_TRAY = WM_APP + 1;
enum { TIMER_CHECK = 1, TIMER_GROW = 2 };
enum { MENU_EXIT = 2, MENU_SHORTCUT = 3, MENU_RESET = 4, MENU_POSITION = 100, MENU_TRANSPARENCY = 200 };
static const wchar_t* WINDOW_CLASS = L"ChunkAlertOverlay";

static HWND g_window;    // o aviso em si
static HWND g_menuOwner; // janela invisivel, dona do menu: assim o aviso nunca recebe foco
static UINT g_taskbarCreated;
static std::wstring g_optionsPath;
static FILETIME g_lastWrite = {};
static int g_distance = 0; // 0 = ainda nao lido
static int g_position = 0; // indice em POSITIONS
static int g_transparency = DEFAULT_TRANSPARENCY;
static DWORD g_previewUntil = 0; // 0 = sem exemplo na tela
static RECT g_lastGame = {};
static bool g_visible = false;
static DWORD g_shownAt = 0;

// O que esta desenhado agora, para so redesenhar quando algo mudar
struct Panel {
	int distance = 0;
	bool online = false;
	int position = 0;
	int transparency = 0;
	RECT game = {};
	bool operator==(const Panel& o) const {
		return distance == o.distance && online == o.online && position == o.position
				&& transparency == o.transparency && EqualRect(&game, &o.game);
	}
};
static Panel g_panel;

// ---------- Ajustes salvos (registro do Windows, so deste usuario) ----------

// Valor ausente ou fora da faixa vira o padrao, entao um ajuste estragado nunca esconde o aviso
static int loadSetting(const wchar_t* name, int fallback, int maximum) {
	DWORD value = 0, size = sizeof(value);
	if (RegGetValueW(HKEY_CURRENT_USER, SETTINGS_KEY, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) return fallback;
	return value <= (DWORD) maximum ? (int) value : fallback;
}

static void saveSettings() {
	DWORD position = g_position, transparency = g_transparency;
	RegSetKeyValueW(HKEY_CURRENT_USER, SETTINGS_KEY, L"Posicao", REG_DWORD, &position, sizeof(position));
	RegSetKeyValueW(HKEY_CURRENT_USER, SETTINGS_KEY, L"Transparencia", REG_DWORD, &transparency, sizeof(transparency));
}

// ---------- Leitura do options.txt ----------

// Le "renderDistance:N". Devolve 0 se nao achar (ex.: o jogo esta gravando o arquivo agora).
static int readRenderDistance() {
	// Compartilha leitura, escrita e exclusao: nunca atrapalha o jogo ao salvar
	HANDLE file = CreateFileW(g_optionsPath.c_str(), GENERIC_READ,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE) return 0;
	std::string text(256 * 1024, '\0');
	DWORD size = 0;
	bool ok = ReadFile(file, &text[0], (DWORD) text.size(), &size, nullptr);
	CloseHandle(file);
	if (!ok) return 0;
	text.resize(size);

	const std::string key = "\nrenderDistance:";
	size_t start = text.find(key);
	if (start == std::string::npos) return 0;
	start += key.size();
	size_t end = text.find('\n', start);
	if (end == std::string::npos) return 0; // linha incompleta
	int value = atoi(text.substr(start, end - start).c_str());
	return value >= 2 && value <= 1024 ? value : 0;
}

// So abre o arquivo quando a data de modificacao muda
static void refreshDistance() {
	WIN32_FILE_ATTRIBUTE_DATA info;
	if (!GetFileAttributesExW(g_optionsPath.c_str(), GetFileExInfoStandard, &info)) return;
	if (g_distance != 0 && CompareFileTime(&info.ftLastWriteTime, &g_lastWrite) == 0) return;
	int value = readRenderDistance();
	if (value == 0) return; // mantem o valor anterior e tenta de novo depois
	g_distance = value;
	g_lastWrite = info.ftLastWriteTime;
}

// ---------- Janela do jogo ----------

// Caminho completo do programa, em minusculas. Vazio se o Windows nao permitir ler.
static std::wstring processPath(DWORD pid) {
	HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!process) return L"";
	wchar_t path[MAX_PATH * 4];
	DWORD length = ARRAYSIZE(path);
	bool ok = QueryFullProcessImageNameW(process, 0, path, &length);
	CloseHandle(process);
	if (!ok) return L"";
	CharLowerW(path);
	return path;
}

static std::wstring windowProcessPath(HWND window) {
	DWORD pid = 0;
	GetWindowThreadProcessId(window, &pid);
	return processPath(pid);
}

static bool isJava(const std::wstring& path) {
	std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
	return name == L"javaw.exe" || name == L"java.exe";
}

// Pastas do launcher oficial: Microsoft Store, instalador classico e .minecraft
static bool isMinecraftFolder(const std::wstring& path) {
	return path.find(L"microsoft.4297127d64ec6_") != std::wstring::npos
			|| path.find(L"\\minecraft launcher\\") != std::wstring::npos
			|| path.find(L"\\.minecraft\\") != std::wstring::npos;
}

static BOOL CALLBACK findOpenWindow(HWND window, LPARAM found) {
	if (!IsWindowVisible(window)) return TRUE; // minimizada conta como visivel
	wchar_t title[64];
	GetWindowTextW(window, title, ARRAYSIZE(title));
	if (wcsncmp(title, L"Minecraft", 9) != 0) return TRUE;
	// O Windows pode manter janelas de aplicativos fechados "encobertas"; essas nao contam
	DWORD cloaked = 0;
	if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked == DWM_CLOAKED_APP) return TRUE;
	std::wstring path = windowProcessPath(window);
	bool launcher = wcsncmp(title, L"Minecraft Launcher", 18) == 0 && isMinecraftFolder(path);
	if (!launcher && !isJava(path)) return TRUE;
	*(bool*) found = true;
	return FALSE;
}

// Verdadeiro se o jogo ou o launcher estiver aberto.
// O launcher e procurado pela janela, porque ele pode deixar processos ocultos depois de fechado.
// O jogo tambem e procurado pelo processo, porque demora para mostrar a janela ao carregar.
static bool isMinecraftOpen() {
	bool found = false;
	EnumWindows(findOpenWindow, (LPARAM) &found);
	if (found) return true;
	HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (list == INVALID_HANDLE_VALUE) return true; // na duvida, nao fecha
	PROCESSENTRY32W entry = {};
	entry.dwSize = sizeof(entry);
	for (BOOL more = Process32FirstW(list, &entry); more && !found; more = Process32NextW(list, &entry)) {
		if (lstrcmpiW(entry.szExeFile, L"javaw.exe") && lstrcmpiW(entry.szExeFile, L"java.exe")) continue;
		found = isMinecraftFolder(processPath(entry.th32ProcessID));
	}
	CloseHandle(list);
	return found;
}

// Decide se esta na hora de encerrar o programa junto com o Minecraft
static bool shouldClose() {
	static bool everOpen = false;
	static DWORD lastOpen = GetTickCount();
	if (isMinecraftOpen()) {
		everOpen = true;
		lastOpen = GetTickCount();
		return false;
	}
	return GetTickCount() - lastOpen >= (everOpen ? CLOSE_AFTER_MS : GIVE_UP_MS);
}

// Verdadeiro se a janela em primeiro plano for o Minecraft oficial.
// O jogo coloca "*" no titulo quando esta modificado ("Minecraft* 1.20.1"); esses usam outra pasta.
static bool findGame(Panel& panel) {
	HWND window = GetForegroundWindow();
	if (!window || IsIconic(window)) return false;
	wchar_t raw[256];
	GetWindowTextW(window, raw, ARRAYSIZE(raw));
	std::wstring title = raw;
	const std::wstring prefix = L"Minecraft ";
	if (title.compare(0, prefix.size(), prefix) != 0) return false;
	if (title.size() <= prefix.size() || !iswdigit(title[prefix.size()])) return false;
	if (!isJava(windowProcessPath(window))) return false;

	// Titulo no servidor: "Minecraft 26.4.1 - Multijogador (...)" ou "- Multiplayer (...)"
	size_t dash = title.find(L" - ");
	panel.online = dash != std::wstring::npos && title.compare(dash + 3, 5, L"Multi") == 0;

	GetClientRect(window, &panel.game);
	MapWindowPoints(window, nullptr, (POINT*) &panel.game, 2);
	return panel.game.bottom - panel.game.top > 100;
}

// ---------- Desenho ----------

// Quanto a area carregada cresce em relacao ao limite. Ex.: 24 chunks = +120%
static int extraAreaPercent(int distance) {
	double side = 2.0 * distance + 1, limitSide = 2.0 * g_limit + 1;
	return (int) std::lround((side * side / (limitSide * limitSide) - 1) * 100);
}

static void drawChart(Graphics& g, Color color, float progress) {
	// Sobe com pequenas quedas, como uma acao em alta
	static const float trend[] = {0.05f, 0.25f, 0.15f, 0.48f, 0.36f, 0.68f, 0.56f, 1.0f};
	const int count = ARRAYSIZE(trend);
	const float x = 7, y = 9, w = 34, h = 21;

	Pen grid(Color(60, 255, 255, 255), 1);
	g.DrawLine(&grid, x, y + h, x + w + 4, y + h);
	g.DrawLine(&grid, x, y + h / 2, x + w + 4, y + h / 2);

	PointF points[ARRAYSIZE(trend)];
	int used = 0;
	float position = progress * (count - 1);
	for (int i = 0; i < count && i <= position; i++) {
		points[used++] = PointF(x + w * i / (count - 1), y + h * (1 - trend[i]));
	}
	int last = used - 1;
	if (last < count - 1) { // ponta da linha entre dois pontos
		float f = position - last;
		float value = trend[last] + (trend[last + 1] - trend[last]) * f;
		points[used++] = PointF(x + w * position / (count - 1), y + h * (1 - value));
	}
	Pen line(color, 2);
	line.SetLineJoin(LineJoinRound);
	g.DrawLines(&line, points, used);

	// Seta de alta na ponta
	PointF tip = points[used - 1];
	PointF arrow[] = {PointF(tip.X, tip.Y - 5), PointF(tip.X - 4.5f, tip.Y + 2), PointF(tip.X + 4.5f, tip.Y + 2)};
	SolidBrush brush(color);
	g.FillPolygon(&brush, arrow, 3);
}

static void drawPanel() {
	const Panel& p = g_panel;
	// Ate 1080 linhas usa SIZE_FACTOR; em telas maiores (1440p, 4K) cresce junto
	float scale = SIZE_FACTOR * std::max(1.0f, std::min(2.5f, (p.game.bottom - p.game.top) / 1080.0f));
	// Em janela pequena, nunca passa de 40% da largura do jogo
	scale = std::min(scale, (p.game.right - p.game.left) * 0.4f / PANEL_W);
	SIZE size = {(LONG) (PANEL_W * scale), (LONG) (PANEL_H * scale)};
	float progress = std::min(1.0f, (GetTickCount() - g_shownAt) / (float) GROW_MS);

	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = size.cx;
	info.bmiHeader.biHeight = -size.cy;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	void* bits = nullptr;
	HDC screen = GetDC(nullptr);
	HDC memory = CreateCompatibleDC(screen);
	HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (bitmap) {
		HGDIOBJ old = SelectObject(memory, bitmap);
		{
			Bitmap canvas(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, (BYTE*) bits);
			Graphics g(&canvas);
			g.SetSmoothingMode(SmoothingModeAntiAlias);
			g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
			g.Clear(Color(255, 16, 20, 24));
			g.ScaleTransform(scale, scale);

			Color accent = p.online ? Color(255, 255, 92, 92) : Color(255, 255, 167, 38);
			SolidBrush accentBrush(accent), white(Color(255, 255, 255, 255));
			g.FillRectangle(&accentBrush, 0.0f, 0.0f, 2.0f, (float) PANEL_H);
			drawChart(g, accent, progress);

			// Segoe UI e a fonte padrao do Windows; se faltar, usa outra sem serifa
			FontFamily segoe(L"Segoe UI");
			const FontFamily* family = segoe.IsAvailable() ? &segoe : FontFamily::GenericSansSerif();
			Font bold(family, 12, FontStyleBold, UnitPixel);
			Font small(family, 11, FontStyleRegular, UnitPixel);
			std::wstring chunks = std::to_wstring(p.distance) + L" chunks";
			std::wstring extra = L"+" + std::to_wstring(extraAreaPercent(p.distance)) + L"%";
			std::wstring advice = (p.online ? L"Online: use at\u00E9 " : L"Reduza para ") + std::to_wstring(g_limit);
			g.DrawString(chunks.c_str(), -1, &bold, PointF(49, 3), &white);
			StringFormat right;
			right.SetAlignment(StringAlignmentFar);
			g.DrawString(extra.c_str(), -1, &bold, RectF(100, 3, PANEL_W - 102.0f, 17), &right, &accentBrush);
			g.DrawString(advice.c_str(), -1, &small, PointF(49, 18), &white);
			g.Flush(FlushIntentionSync);
		}
		POINT source = {0, 0};
		int margin = (int) (PANEL_MARGIN * scale / SIZE_FACTOR);
		// Folga entre o jogo e o aviso, repartida conforme a posicao: 0 = inicio, 1 = meio, 2 = fim
		const Position& place = POSITIONS[p.position];
		LONG freeX = p.game.right - p.game.left - size.cx - 2 * margin;
		LONG freeY = p.game.bottom - p.game.top - size.cy - 2 * margin;
		POINT target = {p.game.left + margin + freeX * place.h / 2, p.game.top + margin + freeY * place.v / 2};
		BLENDFUNCTION blend = {AC_SRC_OVER, 0, (BYTE) (255 * (100 - p.transparency) / 100), AC_SRC_ALPHA};
		UpdateLayeredWindow(g_window, screen, &target, &size, memory, &source, 0, &blend, ULW_ALPHA);
		SelectObject(memory, old);
		DeleteObject(bitmap);
	}
	DeleteDC(memory);
	ReleaseDC(nullptr, screen);
	if (progress >= 1) KillTimer(g_window, TIMER_GROW);
}

// ---------- Icone perto do relogio ----------

static void updateTray(DWORD action) {
	static int shownDistance = -1;
	if (action == NIM_MODIFY && shownDistance == g_distance) return;
	shownDistance = g_distance;
	NOTIFYICONDATAW data = {};
	data.cbSize = sizeof(data);
	data.hWnd = g_window;
	data.uID = 1;
	data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
	data.uCallbackMessage = WM_TRAY;
	data.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
	std::wstring tip = g_distance == 0
			? L"Chunk Alert: options.txt n\u00E3o encontrado"
			: L"Chunk Alert: " + std::to_wstring(g_distance) + L" chunks (limite " + std::to_wstring(g_limit) + L")";
	lstrcpynW(data.szTip, tip.c_str(), ARRAYSIZE(data.szTip));
	Shell_NotifyIconW(action, &data);
}

static std::wstring programPath() {
	wchar_t path[MAX_PATH * 4];
	GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
	return path;
}

// ---------- Abrir junto com o Minecraft ----------

// Procura o Minecraft Launcher da Microsoft Store na lista de aplicativos do Windows
static std::wstring findStoreLauncher() {
	const std::wstring family = L"Microsoft.4297127D64EC6_8wekyb3d8bbwe!";
	std::wstring found;
	IShellItem* folder = nullptr;
	if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))) return found;
	IEnumShellItems* items = nullptr;
	if (SUCCEEDED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) {
		IShellItem* item = nullptr;
		while (found.empty() && items->Next(1, &item, nullptr) == S_OK) {
			wchar_t* name = nullptr;
			if (SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &name))) {
				if (std::wstring(name).compare(0, family.size(), family) == 0) found = L"shell:AppsFolder\\" + std::wstring(name);
				CoTaskMemFree(name);
			}
			item->Release();
		}
		items->Release();
	}
	folder->Release();
	return found;
}

// Instalador classico do site minecraft.net
static std::wstring findClassicLauncher() {
	for (int folder : {CSIDL_PROGRAM_FILESX86, CSIDL_PROGRAM_FILES}) {
		wchar_t base[MAX_PATH];
		if (FAILED(SHGetFolderPathW(nullptr, folder, nullptr, 0, base))) continue;
		std::wstring path = std::wstring(base) + L"\\Minecraft Launcher\\MinecraftLauncher.exe";
		if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return path;
	}
	return L"";
}

static void openLauncher() {
	std::wstring target = findStoreLauncher();
	if (target.empty()) target = findClassicLauncher();
	bool ok = !target.empty() && (INT_PTR) ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
	if (!ok) {
		MessageBoxW(nullptr, L"N\u00E3o consegui abrir o Minecraft Launcher. Abra por ele mesmo: o alerta j\u00E1 est\u00E1 ligado.",
				APP_NAME, MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
	}
}

// Pasta fixa do programa, dentro de AppData/Local do usuario
static std::wstring installedPath() {
	wchar_t base[MAX_PATH];
	if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, base))) return L"";
	return std::wstring(base) + L"\\ChunkAlert\\ChunkAlert.exe";
}

// Copia este programa para a pasta fixa. Assim o atalho continua valendo mesmo que o
// arquivo baixado seja apagado, movido ou tenha sido aberto de dentro do .zip.
static bool installCopy() {
	std::wstring source = programPath(), target = installedPath();
	if (target.empty()) return false;
	if (lstrcmpiW(source.c_str(), target.c_str()) == 0) return true; // ja e a copia fixa
	CreateDirectoryW(target.substr(0, target.find_last_of(L'\\')).c_str(), nullptr);
	for (int attempt = 0; attempt < 10; attempt++) { // a versao anterior pode estar terminando de fechar
		if (CopyFileW(source.c_str(), target.c_str(), FALSE)) return true;
		Sleep(200);
	}
	return false;
}

static std::wstring shortcutPath() {
	wchar_t desktop[MAX_PATH];
	if (FAILED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, desktop))) return L"";
	return std::wstring(desktop) + L"\\Minecraft + Alerta.lnk";
}

// Grava na Area de Trabalho o atalho que abre o alerta e o launcher de uma vez
static bool saveShortcut() {
	std::wstring path = shortcutPath();
	if (path.empty() || !installCopy()) return false;
	IShellLinkW* link = nullptr;
	if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) return false;
	std::wstring program = installedPath();
	link->SetPath(program.c_str());
	link->SetArguments(L"--jogar");
	link->SetWorkingDirectory(program.substr(0, program.find_last_of(L'\\')).c_str());
	link->SetDescription(L"Abre o alerta de chunks e o Minecraft Launcher");
	bool ok = false;
	IPersistFile* file = nullptr;
	if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&file)))) {
		ok = SUCCEEDED(file->Save(path.c_str(), TRUE));
		file->Release();
	}
	link->Release();
	return ok;
}

static void createShortcut() {
	bool ok = saveShortcut();
	MessageBoxW(nullptr, ok
			? L"Atalho \"Minecraft + Alerta\" criado na \u00C1rea de Trabalho.\n\nVoc\u00EA j\u00E1 pode apagar o arquivo baixado: o atalho usa uma c\u00F3pia pr\u00F3pria."
			: L"N\u00E3o consegui criar o atalho.",
			APP_NAME, MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONWARNING) | MB_SETFOREGROUND);
}

// Se o atalho ja existe, conserta e atualiza para esta versao, sem precisar criar de novo
static void repairShortcut() {
	if (lstrcmpiW(programPath().c_str(), installedPath().c_str()) == 0) return;
	if (GetFileAttributesW(shortcutPath().c_str()) != INVALID_FILE_ATTRIBUTES) saveShortcut();
}

static void check();

// Mostra um exemplo por alguns segundos, para ver o ajuste sem precisar voltar ao jogo
static void applySettings() {
	saveSettings();
	g_previewUntil = GetTickCount() + PREVIEW_MS;
	check();
}

static void showMenu() {
	HMENU positions = CreatePopupMenu();
	for (int i = 0; i < POSITION_COUNT; i++) AppendMenuW(positions, MF_STRING, MENU_POSITION + i, POSITIONS[i].name);
	CheckMenuRadioItem(positions, 0, POSITION_COUNT - 1, g_position, MF_BYPOSITION);

	HMENU levels = CreatePopupMenu();
	for (int value = 0; value <= MAX_TRANSPARENCY; value += 10) {
		std::wstring text = std::to_wstring(value) + L"% transparente, " + std::to_wstring(100 - value) + L"% opaco";
		if (value == DEFAULT_TRANSPARENCY) text += L" (padr\u00E3o)";
		AppendMenuW(levels, MF_STRING, MENU_TRANSPARENCY + value, text.c_str());
	}
	CheckMenuRadioItem(levels, 0, MAX_TRANSPARENCY / 10, g_transparency / 10, MF_BYPOSITION);

	HMENU menu = CreatePopupMenu();
	AppendMenuW(menu, MF_POPUP, (UINT_PTR) positions, L"Posi\u00E7\u00E3o");
	AppendMenuW(menu, MF_POPUP, (UINT_PTR) levels, L"Transpar\u00EAncia e opacidade");
	AppendMenuW(menu, MF_STRING, MENU_RESET, L"Restaurar padr\u00E3o");
	AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(menu, MF_STRING, MENU_SHORTCUT, L"Criar atalho \"Minecraft + Alerta\"");
	AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
	AppendMenuW(menu, MF_STRING, MENU_EXIT, L"Sair");
	POINT cursor;
	GetCursorPos(&cursor);
	SetForegroundWindow(g_menuOwner);
	int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, g_menuOwner, nullptr);
	DestroyMenu(menu);
	if (choice >= MENU_TRANSPARENCY) {
		g_transparency = choice - MENU_TRANSPARENCY;
		applySettings();
	} else if (choice >= MENU_POSITION) {
		g_position = choice - MENU_POSITION;
		applySettings();
	} else if (choice == MENU_RESET) {
		g_position = 0;
		g_transparency = DEFAULT_TRANSPARENCY;
		applySettings();
	}
	if (choice == MENU_SHORTCUT) createShortcut();
	if (choice == MENU_EXIT) DestroyWindow(g_window);
}

// ---------- Ciclo principal ----------

static void check() {
	if (shouldClose()) {
		DestroyWindow(g_window); // tira o icone da bandeja e encerra
		return;
	}
	refreshDistance();
	updateTray(NIM_MODIFY);
	Panel next;
	bool inGame = findGame(next);
	if (inGame) g_lastGame = next.game;
	bool show = g_distance > g_limit && inGame;
	next.distance = g_distance;

	if (g_previewUntil && (LONG) (g_previewUntil - GetTickCount()) <= 0) g_previewUntil = 0;
	if (g_previewUntil && !show) { // exemplo: usa o lugar do jogo ou, sem jogo, a tela principal
		show = true;
		next.online = false;
		next.distance = std::max(g_distance, g_limit + 8);
		next.game = g_lastGame;
		if (IsRectEmpty(&next.game)) SetRect(&next.game, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
	}
	if (!show) {
		if (g_visible) ShowWindow(g_window, SW_HIDE);
		g_visible = false;
		return;
	}
	next.position = g_position;
	next.transparency = g_transparency;
	if (g_visible && next == g_panel) return;
	bool restart = !g_visible || next.distance != g_panel.distance;
	g_panel = next;
	if (restart) {
		g_shownAt = GetTickCount();
		SetTimer(g_window, TIMER_GROW, 50, nullptr);
	}
	drawPanel();
	// Mostra por cima, sem tirar o foco do jogo
	SetWindowPos(g_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
	g_visible = true;
}

static LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
	if (message == g_taskbarCreated && g_taskbarCreated) { // o Explorer reiniciou
		updateTray(NIM_ADD);
		return 0;
	}
	switch (message) {
	case WM_TIMER:
		if (w == TIMER_CHECK) check();
		else if (g_visible) drawPanel();
		else KillTimer(window, TIMER_GROW);
		return 0;
	case WM_TRAY:
		if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_LBUTTONUP) showMenu();
		return 0;
	case WM_DESTROY:
		updateTray(NIM_DELETE);
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(window, message, w, l);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
	// So um alerta por vez: se ja houver um aberto (ate de versao antiga), ele fecha e este assume
	HWND previous = FindWindowW(WINDOW_CLASS, nullptr);
	if (previous) {
		DWORD pid = 0;
		GetWindowThreadProcessId(previous, &pid);
		HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
		PostMessageW(previous, WM_CLOSE, 0, 0);
		if (process) {
			WaitForSingleObject(process, 3000);
			CloseHandle(process);
		}
	}
	CreateMutexW(nullptr, TRUE, L"ChunkAlertSingleInstance");
	if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

	// Coordenadas reais em telas com zoom do Windows (125%, 150%...)
	if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) SetProcessDPIAware();

	wchar_t appData[MAX_PATH];
	if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, appData))) {
		g_optionsPath = std::wstring(appData) + L"\\.minecraft\\options.txt";
	}
	// Opcional: ChunkAlert.exe --limite 12 --options "D:\pasta\options.txt"
	// Atalho "Minecraft + Alerta": ChunkAlert.exe --jogar
	int count = 0;
	bool play = false;
	wchar_t** args = CommandLineToArgvW(GetCommandLineW(), &count);
	for (int i = 1; args && i < count; i++) {
		if (!lstrcmpiW(args[i], L"--jogar")) play = true;
		if (i + 1 >= count) break;
		if (!lstrcmpiW(args[i], L"--limite")) g_limit = std::max(2, _wtoi(args[i + 1]));
		if (!lstrcmpiW(args[i], L"--options")) g_optionsPath = args[i + 1];
	}
	LocalFree(args);

	GdiplusStartupInput input;
	ULONG_PTR token;
	if (GdiplusStartup(&token, &input, nullptr) != Ok) return 1;

	WNDCLASSW type = {};
	type.lpfnWndProc = windowProc;
	type.hInstance = instance;
	type.lpszClassName = WINDOW_CLASS;
	RegisterClassW(&type);
	// LAYERED = transparencia; TRANSPARENT = cliques passam para o jogo; NOACTIVATE = nunca rouba o foco
	g_window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
			type.lpszClassName, APP_NAME, WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
	g_menuOwner = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
	if (!g_window || !g_menuOwner) return 1;
	g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

	g_position = loadSetting(L"Posicao", 0, POSITION_COUNT - 1);
	g_transparency = loadSetting(L"Transparencia", DEFAULT_TRANSPARENCY, MAX_TRANSPARENCY) / 10 * 10;
	refreshDistance();
	updateTray(NIM_ADD);
	// O alerta agora abre e fecha com o Minecraft: remove o "Iniciar com o Windows" das versoes 2 e 3
	RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, APP_NAME);
	SetTimer(g_window, TIMER_CHECK, 1000, nullptr); // confere uma vez por segundo

	repairShortcut();
	if (play) openLauncher();

	MSG message;
	while (GetMessageW(&message, nullptr, 0, 0) > 0) {
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	GdiplusShutdown(token);
	CoUninitialize();
	return 0;
}
