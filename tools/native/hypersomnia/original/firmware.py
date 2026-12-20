"""Monta em build-hypersomnia um perfil isolado do CelerOS para a bancada."""

from pathlib import Path
import subprocess
import shutil
from build import out, base, write

root = base.ROOT
fw = out / "firmware"
fw.mkdir(exist_ok=True)
for name in ("components", "boards", "tools", "data"):
    if not (fw / name).exists():
        (fw / name).symlink_to(root / name, target_is_directory=True)
for name in ("partitions_16MB.csv", "sdkconfig.defaults", "dependencies.lock"):
    if not (fw / name).exists():
        shutil.copyfile(root / name, fw / name)
subprocess.run(
    ["rsync", "-a", "--exclude=Runtime/JsNative.cpp", str(root / "main") + "/", str(fw / "main") + "/"],
    check=True,
)
profile = (
    (root / "CMakeLists.txt").read_text()
    + f"""
idf_component_get_property(mainlib main COMPONENT_LIB)
add_library(hypersomnia STATIC IMPORTED)
set_target_properties(hypersomnia PROPERTIES IMPORTED_LOCATION "{out}/libhypersomnia.a")
target_link_libraries(${{mainlib}} PRIVATE hypersomnia)
target_compile_options(${{mainlib}} PRIVATE -Os)
"""
)
write(fw / "CMakeLists.txt", profile)
cpp = Path("main/Runtime/JsNative.cpp")
s = (root / cpp).read_text()


def replace(a, b):
    global s
    if s.count(a) != 1:
        raise ValueError(a)
    s = s.replace(a, b)


replace(
    '#include "esp_async_memcpy.h"',
    '''#include "esp_async_memcpy.h"
#include "../../tools/native/hypersomnia/original/worker.hpp"''',
)
replace(
    "void releaseWorker(NativeModule* m) {",
    """void releaseWorker(NativeModule* m) {
    hyper_worker::call(m,-1,nullptr);""",
)
replace(
    "        memcpy(scratch, &io, sizeof(io));",
    """        HyperIO ext{io,0x41525948u,hyper_worker::call};
        if (scratchSize >= sizeof(ext)) {
            ext.io.size=sizeof(ext);
            memcpy(scratch,&ext,sizeof(ext));
        } else memcpy(scratch,&io,sizeof(io));""",
)
write(fw / cpp, s)
print(fw)
