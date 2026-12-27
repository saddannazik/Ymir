import re, sys, json, os
FUNCS = r'(?:BeginMenu|MenuItem|SeparatorText|Checkbox|Button|SmallButton|Selectable|TextUnformatted|SetItemTooltip|SetTooltip|TextDisabled|Text|TextWrapped|BulletText|RadioButton|BeginTabItem|CollapsingHeader|TreeNode|TreeNodeEx|BeginCombo|SliderFloat|SliderInt|DragFloat|DragInt|InputText|InputInt|Combo|LabelText|TextColored)'
LIT = r'"(?:[^"\\\n]|\\.)*"'
SEQ = rf'{LIT}(?:\s*{LIT})*'
# TextColored(color, "...") : literal is 2nd arg
pat1 = re.compile(rf'(ImGui::(?!TextColored){FUNCS}\(\s*)({SEQ})(?=\s*[,)])')
pat2 = re.compile(rf'(ImGui::TextColored\(\s*[^,()]*(?:\([^()]*\))?[^,()]*,\s*)({SEQ})(?=\s*[,)])')
def keep(lit):
    s = ''.join(re.findall(LIT, lit))
    inner = re.sub(r'"\s*"', '', s)[1:-1]
    if not inner or inner.startswith('##') or inner.startswith('###'): return None
    vis = inner.split('##')[0]
    if not re.search(r'[A-Za-zÀ-ú]', vis): return None
    return inner
def process(path, start=1, end=10**9, out=None):
    lines = open(path, encoding='utf-8').read().split('\n')
    head = '\n'.join(lines[:start-1]); body = '\n'.join(lines[start-1:end]); tail = '\n'.join(lines[end:])
    found = []
    def rep(m):
        inner = keep(m.group(2))
        if inner is None: return m.group(0)
        found.append(inner.split('##')[0])
        return f'{m.group(1)}TR({m.group(2)})'
    body = pat1.sub(rep, body); body = pat2.sub(rep, body)
    parts = [p for p in (head, body, tail)]
    text = '\n'.join([head] if start > 1 else []) 
    new = (head + '\n' if start > 1 else '') + body + ('\n' + tail if end < len(lines) else '')
    if 'app/i18n.hpp' not in new:
        i = new.index('#include', new.index('#include')+1) if new.count('#include')>1 else new.index('#include')
        new = new[:i] + '#include <app/i18n.hpp>\n' + new[i:]
    open(path, 'w', encoding='utf-8').write(new)
    return found
if __name__ == '__main__':
    allf = []
    for spec in sys.argv[2:]:
        p, *rng = spec.split(':')
        s, e = (int(rng[0]), int(rng[1])) if rng else (1, 10**9)
        allf += process(p, s, e)
    old = json.load(open(sys.argv[1])) if os.path.exists(sys.argv[1]) else []
    for f in allf:
        if f not in old: old.append(f)
    json.dump(old, open(sys.argv[1], 'w'), ensure_ascii=False, indent=0)
    print(len(allf), 'wrapped;', len(old), 'unique total')
