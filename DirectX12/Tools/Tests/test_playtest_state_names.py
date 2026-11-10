from pathlib import Path
import re

root = Path(__file__).resolve().parents[3] / 'DirectX12/SourceCode'
recorder = (root / '99_Utility/Debug/PlaytestRecorder.cpp').read_text(encoding='utf-8-sig')

for namespace, path in [
    ('PlayerState', '00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateID.h'),
    ('BossState', '00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateID.h'),
]:
    header = (root / path).read_text(encoding='utf-8-sig')
    enum = re.search(r'enum class eID\s*\{(.*?)\}', header, re.S).group(1)
    enum = re.sub(r'//[^\n]*', '', enum)
    names = re.findall(r'\b([A-Za-z]\w*)\s*(?:=\s*\d+)?\s*,', enum)
    function = re.search(r'const char\* ToString\(' + namespace + r'::eID Id\).*?\n\s*\}', recorder, re.S).group(0)
    for name in names:
        if name == 'None':
            continue
        pattern = r'case\s+' + namespace + r'::eID::' + re.escape(name) + r'\s*:\s*return\s+"' + re.escape(name) + r'"\s*;'
        if not re.search(pattern, function):
            raise SystemExit(f'{namespace}::{name}: missing or incorrect name')
    if 'default:' not in function or 'return "(Unknown)";' not in function:
        raise SystemExit(f'{namespace}: unknown fallback missing')
    print(f'{namespace}: {len(names)-1} state names and fallback verified')
