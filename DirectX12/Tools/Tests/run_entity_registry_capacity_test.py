"""Run the capacity boundary test from an MSVC developer command prompt."""
from pathlib import Path
import shutil
import subprocess
import uuid

tests = Path(__file__).resolve().parent
directx = tests.parents[1]
repo = directx.parent
fixture = repo / '.ai-project' / 'technical' / 'dispatch' / ('entity_capacity_' + uuid.uuid4().hex)
fixture.mkdir(parents=True)
ecs = directx / 'SourceCode' / '99_Utility' / 'ECS'
shutil.copy2(ecs / 'EntityRegistry.h', fixture / 'EntityRegistry.h')
types = (ecs / 'EntityTypes.h').read_text(encoding='utf-8-sig')
if types.count('0xFFFFFFFF') != 1:
    raise RuntimeError('Entity invalid-index definition changed')
(fixture / 'EntityTypes.h').write_text(types.replace('0xFFFFFFFF', '3'), encoding='utf-8-sig')
shutil.copy2(tests / 'EntityRegistryCapacityTest.cpp', fixture / 'capacity_test.cpp')

for name, flags in [('debug', ['/MDd', '/Od', '/D_DEBUG']), ('release', ['/MD', '/O2', '/DNDEBUG'])]:
    exe = fixture / ('capacity_' + name + '.exe')
    subprocess.run(['cl', '/nologo', '/utf-8', '/std:c++20', '/EHsc', '/W4', '/WX', *flags,
                    str(fixture / 'capacity_test.cpp'), '/Fe:' + str(exe)], cwd=fixture, check=True)
    subprocess.run([str(exe)], cwd=fixture, check=True)
print('Capacity boundary passed in Debug and Release:', fixture)

# 世代番号を8ビットに縮め、一周後に古いEntityが復活しないことを検証する.
registry = (ecs / 'EntityRegistry.h').read_text(encoding='utf-8-sig')
if 'std::uint32_t' not in registry or 'std::uint32_t' not in types:
    raise RuntimeError('Entity generation type definition changed')
(fixture / 'EntityRegistry.h').write_text(registry.replace('std::uint32_t', 'std::uint8_t'), encoding='utf-8-sig')
(fixture / 'EntityTypes.h').write_text(types.replace('std::uint32_t', 'std::uint8_t').replace('0xFFFFFFFF', '3'), encoding='utf-8-sig')
shutil.copy2(tests / 'EntityRegistryGenerationTest.cpp', fixture / 'generation_test.cpp')
for name, flags in [('debug', ['/MDd', '/Od', '/D_DEBUG']), ('release', ['/MD', '/O2', '/DNDEBUG'])]:
    exe = fixture / ('generation_' + name + '.exe')
    subprocess.run(['cl', '/nologo', '/utf-8', '/std:c++20', '/EHsc', '/W4', '/WX', *flags,
                    str(fixture / 'generation_test.cpp'), '/Fe:' + str(exe)], cwd=fixture, check=True)
    subprocess.run([str(exe)], cwd=fixture, check=True)
print('Generation wrap passed in Debug and Release:', fixture)
