import glob, importlib.util, json, sys
rows=[]; seen={}
for f in sorted(glob.glob(__import__('os').path.join(__import__('os').path.dirname(__file__), 't*.py'))):
    if f.endswith('gen.py'): continue
    spec=importlib.util.spec_from_file_location('m',f); m=importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
    for r in m.T:
        if r[0] in seen: continue
        seen[r[0]]=1; rows.append(r)
def c(s): return '"' + s.replace('"','\\"') + '"'
out=['#pragma once','','// Visionmir: translation table, generated from tools/i18n. Keys are the Portuguese texts as written in the code.','','#include <array>','','namespace app::i18n {','','struct Entry {','    const char *pt;','    const char *en;','    const char *es;','};','',f'inline constexpr std::array<Entry, {len(rows)}> kTable{{{{']
for pt,en,es in rows: out.append(f'    {{{c(pt)}, {c(en)}, {c(es)}}},')
out+=['}};','','} // namespace app::i18n','']
open(sys.argv[1],'w',encoding='utf-8').write('\n'.join(out))
# coverage
if len(sys.argv)>2:
    want=json.load(open(sys.argv[2]))
    miss=[w for w in want if w not in seen and any(ch.isalpha() for ch in w.replace('%s','').replace('%u','').replace('%d',''))]
    print('missing:',len(miss)); [print(' ',repr(x)) for x in miss]
print(len(rows),'rows')
