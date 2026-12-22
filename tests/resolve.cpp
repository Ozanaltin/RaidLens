#include "../src/bridge.hpp"
#include <cassert>
using namespace rl;
int wmain(int,wchar_t** argv){
 SetDllDirectoryW(argv[1]);assert(LoadLibraryW(join(argv[1],L"obs-frontend-api.dll").c_str()));
 assert(LoadLibraryW(join(argv[1],L"Qt6Widgets.dll").c_str()));
 assert(api.resolve());assert(ob.resolve());puts("Resolved live OBS and Qt entry points");
}
