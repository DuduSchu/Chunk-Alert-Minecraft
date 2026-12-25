// Janela que imita a do Minecraft, usada so nos testes. Compilada como java.exe.
#include <windows.h>

static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM w, LPARAM l) {
	if (message == WM_DESTROY) PostQuitMessage(0);
	return DefWindowProcW(window, message, w, l);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
	WNDCLASSW type = {};
	type.lpfnWndProc = proc;
	type.hInstance = instance;
	type.lpszClassName = L"JogoFalso";
	RegisterClassW(&type);
	HWND window = CreateWindowExW(0, type.lpszClassName, L"Minecraft 26.4.1 - Um jogador",
			WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 1000, 700, nullptr, nullptr, instance, nullptr);
	if (!window) return 1;
	SetForegroundWindow(window);
	MSG message;
	while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
	return 0;
}
