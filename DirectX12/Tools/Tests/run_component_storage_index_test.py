"""Run the reduced-width component index test from an MSVC developer prompt."""
from pathlib import Path
import subprocess
import uuid

tests = Path(__file__).resolve().parent
directx = tests.parents[1]
repo = directx.parent
fixture = repo / '.ai-project' / 'technical' / 'dispatch' / ('component_index_' + uuid.uuid4().hex)
fixture.mkdir(parents=True)
ecs = directx / 'SourceCode' / '99_Utility' / 'ECS'
for name in ('EntityTypes.h', 'ComponentStorage.h'):
    text = (ecs / name).read_text(encoding='utf-8-sig')
    if 'std::uint32_t' not in text or '0xFFFFFFFF' not in text:
        raise RuntimeError(f'Index definition changed in {name}')
    text = text.replace('std::uint32_t', 'std::uint8_t').replace('std::int32_t', 'std::int8_t').replace('0xFFFFFFFF', '0xFF')
    (fixture / name).write_text(text, encoding='utf-8-sig')

for name, flags in [('debug', ['/MDd', '/Od', '/D_DEBUG']), ('release', ['/MD', '/O2', '/DNDEBUG'])]:
    exe = fixture / ('component_index_' + name + '.exe')
    subprocess.run(['cl', '/nologo', '/utf-8', '/std:c++20', '/EHsc', '/W4', '/WX', *flags,
                    '/I' + str(fixture), str(tests / 'ComponentStorageIndexBoundaryTest.cpp'), '/Fe:' + str(exe)], cwd=fixture, check=True)
    subprocess.run([str(exe)], cwd=fixture, check=True)
print('Component index boundary passed in Debug and Release:', fixture)
