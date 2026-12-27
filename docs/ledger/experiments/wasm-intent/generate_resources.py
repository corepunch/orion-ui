from pathlib import Path
import sys,json,hashlib
source=Path(sys.argv[1]); manifest=json.loads(Path(__file__).with_name('resources.json').read_text())
assert len(manifest)==54 and [x['guest'] for x in manifest]==sorted(x['guest'] for x in manifest)
out=['#include <stddef.h>']
for i,row in enumerate(manifest):
 raw=(source/row['source']).read_bytes()
 assert len(raw)==row['bytes'] and hashlib.sha256(raw).hexdigest()==row['sha256']
 out.append('static const unsigned char res%d[]={%s};'%(i,','.join(map(str,raw))))
out.append('static const struct {const char *name;const unsigned char *data;size_t len;} resources[]={')
for i,row in enumerate(manifest): out.append('{"%s",res%d,sizeof(res%d)},'%(row['guest'],i,i))
out.append('};')
(source/'headless_resources_data.h').write_text('\n'.join(out)+'\n')
