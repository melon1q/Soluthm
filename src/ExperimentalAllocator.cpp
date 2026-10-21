// One definition per executable. Do not redirect CRT/COM/Windows allocations:
// their ownership contracts continue to use their original allocators.
#ifdef BMS_USE_MIMALLOC
#include <mimalloc-new-delete.h>
#endif
