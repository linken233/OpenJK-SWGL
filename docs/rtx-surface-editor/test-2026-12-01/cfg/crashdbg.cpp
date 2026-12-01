// crashdbg <exe> <workdir> <args...> : runs the exe under a debugger, prints the stack of a second-chance AV.
#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <string>
#pragma comment(lib, "dbghelp.lib")

int wmain(int argc, wchar_t **argv)
{
	if (argc < 3) return 1;
	std::wstring cmd = L"\"" + std::wstring(argv[1]) + L"\"";
	for (int i = 3; i < argc; i++) { cmd += L" \""; cmd += argv[i]; cmd += L"\""; }
	STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi;
	if (!CreateProcessW(NULL, &cmd[0], NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, argv[2], &si, &pi)) { printf("CreateProcess failed %lu\n", GetLastError()); return 1; }
	printf("PID %lu\n", pi.dwProcessId); fflush(stdout);
	bool symInit = false;
	DEBUG_EVENT ev;
	while (WaitForDebugEvent(&ev, INFINITE)) {
		DWORD cont = DBG_CONTINUE;
		if (ev.dwDebugEventCode == CREATE_PROCESS_DEBUG_EVENT) { CloseHandle(ev.u.CreateProcessInfo.hFile); }
		else if (ev.dwDebugEventCode == LOAD_DLL_DEBUG_EVENT) { CloseHandle(ev.u.LoadDll.hFile); }
		else if (ev.dwDebugEventCode == EXIT_PROCESS_DEBUG_EVENT) { printf("EXIT %lu\n", ev.u.ExitProcess.dwExitCode); break; }
		else if (ev.dwDebugEventCode == EXCEPTION_DEBUG_EVENT) {
			DWORD code = ev.u.Exception.ExceptionRecord.ExceptionCode;
			if (code == EXCEPTION_BREAKPOINT) { cont = DBG_CONTINUE; }
			else if (code == EXCEPTION_ACCESS_VIOLATION || code == 0xC0000409 || code == EXCEPTION_STACK_OVERFLOW || code == EXCEPTION_ILLEGAL_INSTRUCTION) {
				cont = DBG_EXCEPTION_NOT_HANDLED;
				if (!ev.u.Exception.dwFirstChance || code != EXCEPTION_ACCESS_VIOLATION) {
					printf("EXCEPTION 0x%08lX at %p firstChance=%lu\n", code, ev.u.Exception.ExceptionRecord.ExceptionAddress, ev.u.Exception.dwFirstChance);
					HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, ev.dwThreadId);
					if (!symInit) { SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES); SymInitialize(pi.hProcess, NULL, TRUE); symInit = true; }
					CONTEXT ctx = {}; ctx.ContextFlags = CONTEXT_FULL; GetThreadContext(th, &ctx);
					STACKFRAME64 sf = {}; sf.AddrPC.Offset = ctx.Rip; sf.AddrPC.Mode = AddrModeFlat; sf.AddrFrame.Offset = ctx.Rbp; sf.AddrFrame.Mode = AddrModeFlat; sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;
					for (int f = 0; f < 40; f++) {
						if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, pi.hProcess, th, &sf, &ctx, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) break;
						char buf[sizeof(SYMBOL_INFO) + 512]; SYMBOL_INFO *s = (SYMBOL_INFO *)buf; s->SizeOfStruct = sizeof(SYMBOL_INFO); s->MaxNameLen = 511;
						DWORD64 disp = 0; IMAGEHLP_MODULE64 mi = { sizeof(mi) }; SymGetModuleInfo64(pi.hProcess, sf.AddrPC.Offset, &mi);
						IMAGEHLP_LINE64 ln = { sizeof(ln) }; DWORD ld = 0;
						if (SymFromAddr(pi.hProcess, sf.AddrPC.Offset, &disp, s)) {
							if (SymGetLineFromAddr64(pi.hProcess, sf.AddrPC.Offset, &ld, &ln)) printf("  #%d %s!%s+0x%llx  %s:%lu\n", f, mi.ModuleName, s->Name, disp, ln.FileName, ln.LineNumber);
							else printf("  #%d %s!%s+0x%llx\n", f, mi.ModuleName, s->Name, disp);
						} else printf("  #%d %s+0x%llx\n", f, mi.ModuleName, sf.AddrPC.Offset - mi.BaseOfImage);
					}
					fflush(stdout);
					CloseHandle(th);
					if (!ev.u.Exception.dwFirstChance) { TerminateProcess(pi.hProcess, 99); }
				}
			} else cont = DBG_EXCEPTION_NOT_HANDLED;
		}
		ContinueDebugEvent(ev.dwProcessId, ev.dwThreadId, cont);
	}
	return 0;
}
