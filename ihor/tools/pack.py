"""pack.py — собирает группы ресурсов build/res/*.res в build/assets.bin и build/assets.h."""
import glob, pickle, os, struct, sys
from mdart import BUILD, RES

def main():
    blob = bytearray()
    hdr = ['/* создано tools/pack.py */', '#ifndef ASSETS_H', '#define ASSETS_H']
    total = {}; where = {}; fix = []
    for p in sorted(glob.glob(os.path.join(RES, '*.res'))):
        d = pickle.load(open(p, 'rb'))
        grp = os.path.basename(p)[:-4]
        n0 = len(blob)
        for k, v in d.items():
            if k == '_fix':                      # ссылки между ресурсами: (кто, смещение, на кого)
                fix += v
                continue
            if isinstance(v, int):
                hdr.append('#define %s %d' % (k, v))
                continue
            if isinstance(v, str):
                hdr.append(v)
                continue
            al = 2
            if k.startswith('PCM_'):          # звук не должен пересекать границу банка Z80 (32 КБ)
                sz = len(v)
                off = (len(blob) + ASSET_BASE) & 0x7FFF
                if off + sz > 0x8000:
                    blob += b'\0' * (0x8000 - off)
            while len(blob) % al:
                blob.append(0)
            where[k] = len(blob)
            hdr.append('#define %s 0x%X' % (k, len(blob)))
            hdr.append('#define %s_SIZE %d' % (k, len(v)))
            blob += v
        total[grp] = len(blob) - n0
    for a, o, b in fix:
        struct.pack_into('>I', blob, where[a] + o, where[b])
    while len(blob) % 4:
        blob.append(0)
    hdr.append('#define ASSETS_SIZE %d' % len(blob))
    hdr.append('#endif')
    open(os.path.join(BUILD, 'assets.bin'), 'wb').write(blob)
    txt = '\n'.join(hdr) + '\n'
    ph = os.path.join(BUILD, 'assets.h')
    if not os.path.exists(ph) or open(ph, encoding='utf-8').read() != txt:
        open(ph, 'w', encoding='utf-8').write(txt)
    print('assets: %d байт' % len(blob), ' '.join('%s=%dK' % (k, v // 1024) for k, v in total.items()))

ASSET_BASE = 0x80000                          # ресурсы в ROM начинаются с 512 КБ (см. link.ld)
if __name__ == '__main__':
    main()
