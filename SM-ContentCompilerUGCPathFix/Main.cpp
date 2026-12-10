#include <Windows.h>

#include <cstdlib>
#include <cstring>
#include <vector>

// The UGC lookup returns the first UGC whose directory is a substring of the requested path, so ".../Mods/ScrapComputers"
// also matches ".../Mods/ScrapComputers-Playtesting". It looks like this:
//
//     call  std::string::find
//     cmp   rax, [rbp-19h]     ; index < path.size()
//     jb    found
//     test  rdi, rdi
//     jz    next
//
// The cmp + jb are replaced with a jump to a cave that only accepts an exact match.
static const char* gSignature = "E8 ? ? ? ? 48 3B 45 E7 0F 82 ? ? ? ? 48 85 FF 74";
static const size_t gPatchOffset = 5;
static const size_t gPatchSize = 10;

static const BYTE gCave[] = {
	0x49, 0x8B, 0x4E, 0x20,       		// mov rcx, [r14+20h]   ; ugc directory size
	0x48, 0x33, 0x4D, 0xE7,       		// xor rcx, [rbp-19h]   ; ^ path size
	0x48, 0x09, 0xC8,             		// or  rax, rcx         ; | find() index
	0x0F, 0x84, 0x00, 0x00, 0x00, 0x00, // jz found
	0xE9, 0x00, 0x00, 0x00, 0x00		// jmp next
};
static const size_t gCaveFoundOffset = 13;
static const size_t gCaveNextOffset = 18;

struct Pattern {
	std::vector<BYTE> bytes;
	std::vector<bool> mask;
};

static bool buildPattern(const char* signature, Pattern& outputPattern) {
	const char* current = signature;
	while (*current) {
		while (*current == ' ')
			++current;

		if (!*current)
			break;

		if (*current == '?') {
			outputPattern.bytes.push_back(0);
			outputPattern.mask.push_back(false);

			++current;
			if (*current == '?')
				++current;

			continue;
		}

		char byteStr[3] = { 0 };
		byteStr[0] = *current++;
		if (!*current)
			return false;

		byteStr[1] = *current++;

		outputPattern.bytes.push_back(static_cast<BYTE>(strtoul(byteStr, nullptr, 16)));
		outputPattern.mask.push_back(true);
	}

	return !outputPattern.bytes.empty();
}

static BYTE* findPattern(BYTE* regionStart, size_t regionSize, const Pattern& pattern) {
	const size_t patternSize = pattern.bytes.size();
	if (regionSize < patternSize)
		return nullptr;

	for (size_t index = 0; index <= regionSize - patternSize; ++index) {
		bool matched = true;
		for (size_t jndex = 0; jndex < patternSize; ++jndex) {
			if (pattern.mask[jndex] && regionStart[index + jndex] != pattern.bytes[jndex]) {
				matched = false;
				break;
			}
		}

		if (matched)
			return regionStart + index;
	}

	return nullptr;
}

// A rel32 jump has to be able to reach the cave, so it is allocated close to the patch site.
static BYTE* allocateNear(const BYTE* site, size_t size) {
	SYSTEM_INFO info;
	GetSystemInfo(&info);

	const DWORD64 granularity = info.dwAllocationGranularity;
	const DWORD64 origin = reinterpret_cast<DWORD64>(site) & ~(granularity - 1);
	const DWORD64 minAddress = reinterpret_cast<DWORD64>(info.lpMinimumApplicationAddress);
	const DWORD64 maxAddress = reinterpret_cast<DWORD64>(info.lpMaximumApplicationAddress);

	for (DWORD64 offset = granularity; offset < 0x70000000; offset += granularity) {
		const DWORD64 candidates[] = { origin - offset, origin + offset };
		for (const DWORD64 candidate : candidates) {
			if (candidate < minAddress || candidate > maxAddress - size)
				continue;

			void* memory = VirtualAlloc(reinterpret_cast<void*>(candidate), size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
			if (memory)
				return static_cast<BYTE*>(memory);
		}
	}

	return nullptr;
}

// Writes the rel32 operand at destination, relative to the end of it (the last field of jz/jb/jmp rel32).
static void writeRelative(BYTE* destination, const BYTE* target) {
	const INT32 relative = static_cast<INT32>(target - (destination + sizeof(INT32)));
	memcpy(destination, &relative, sizeof(relative));
}

static void attach() {
	HMODULE module = GetModuleHandleA("ContentCompiler.exe");
	if (!module)
		return;

	Pattern pattern;
	if (!buildPattern(gSignature, pattern)) {
		MessageBoxA(nullptr, "Failed to parse the signature", "SM-ContentCompilerUGCPathFix", MB_ICONERROR);
		return;
	}

	BYTE* moduleBase = reinterpret_cast<BYTE*>(module);
	IMAGE_DOS_HEADER* dosHeader = reinterpret_cast<IMAGE_DOS_HEADER*>(moduleBase);
	IMAGE_NT_HEADERS* ntHeaders = reinterpret_cast<IMAGE_NT_HEADERS*>(moduleBase + dosHeader->e_lfanew);

	BYTE* codeStart = moduleBase + ntHeaders->OptionalHeader.BaseOfCode;
	const size_t codeSize = ntHeaders->OptionalHeader.SizeOfCode;

	// There has to be exactly one match, otherwise this is not the executable the patch was made for.
	BYTE* match = findPattern(codeStart, codeSize, pattern);
	if (!match || findPattern(match + 1, codeSize - (match + 1 - codeStart), pattern)) {
		MessageBoxA(nullptr, "Failed to find the UGC lookup. The patch may not be compatible with this version of the executable.", "SM-ContentCompilerUGCPathFix", MB_ICONERROR);
		return;
	}

	BYTE* site = match + gPatchOffset;
	const BYTE* resume = site + gPatchSize;

	INT32 foundRelative;
	memcpy(&foundRelative, site + 6, sizeof(foundRelative));
	const BYTE* found = resume + foundRelative;

	BYTE* cave = allocateNear(site, sizeof(gCave));
	if (!cave) {
		MessageBoxA(nullptr, "Failed to allocate a code cave", "SM-ContentCompilerUGCPathFix", MB_ICONERROR);
		return;
	}

	memcpy(cave, gCave, sizeof(gCave));
	writeRelative(cave + gCaveFoundOffset, found);
	writeRelative(cave + gCaveNextOffset, resume);
	FlushInstructionCache(GetCurrentProcess(), cave, sizeof(gCave));

	DWORD oldProtect;
	if (!VirtualProtect(site, gPatchSize, PAGE_EXECUTE_READWRITE, &oldProtect)) {
		VirtualFree(cave, 0, MEM_RELEASE);
		MessageBoxA(nullptr, "Failed to change memory protection", "SM-ContentCompilerUGCPathFix", MB_ICONERROR);
		return;
	}

	site[0] = 0xE9;
	writeRelative(site + 1, cave);
	memset(site + 5, 0x90, gPatchSize - 5);

	VirtualProtect(site, gPatchSize, oldProtect, &oldProtect);
	FlushInstructionCache(GetCurrentProcess(), site, gPatchSize);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
	if (reason == DLL_PROCESS_ATTACH) {
		DisableThreadLibraryCalls(module);
		attach();
	}

	return TRUE;
}
