// Regression: Client/Locale/Locale.h #defines the Locale feature macros, but
// the client reaches that header only through Client/UI/StdAfx.h. A translation
// unit that includes the client headers without StdAfx (Application.cpp does)
// used to build a CPythonPlayer - and therefore a CPythonApplication - 1560
// bytes smaller than the one `new CPythonApplication` was called in, so
// construction wrote past the allocation and corrupted the neighbouring heap
// (crashing CWindowManager::~CWindowManager on shutdown).
//
// The macros are defined for every client target now; this file fails to
// compile if a target ever loses them again.
#include <Client/Python/Application/PythonApplication.h>

#if !defined(ENABLE_COSTUME_SYSTEM) || !defined(ENABLE_ENERGY_SYSTEM) || \
    !defined(ENABLE_DRAGON_SOUL_SYSTEM) || !defined(ENABLE_NEW_EQUIPMENT_SYSTEM)
#error "the Locale feature macros must be defined for every client target"
#endif

int main()
{
	return 0;
}
