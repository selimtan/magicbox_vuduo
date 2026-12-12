"""Generate native 32-bit video patches from the pinned FBA source snapshots."""
from pathlib import Path
import difflib
import re

ROOT=Path(__file__).resolve().parents[2]

def main():
    for core in ('cps1','cps2','neogeo'):
        base=ROOT/'private/games-work/reference-sources'/('fbalpha2012_'+core)
        changes={}
        def edit(relative,operation):
            path=base/relative;old=path.read_text();new=operation(old)
            if old==new:raise RuntimeError('Expected video source was not changed: '+str(path))
            changes[relative]=(old,new)
        def video(text):
            text=re.sub(r'uint16_t(\s*\*\s*g_fba_(?:frame|rotate_buf))',r'uint32_t\1',text)
            text=re.sub(r'(g_fba_(?:frame|rotate_buf)\s*=\s*)\(uint16_t\*\)',r'\1(uint32_t*)',text)
            text=text.replace('uint16_t *in_ptr','uint32_t *in_ptr').replace('uint16_t *out_ptr','uint32_t *out_ptr')
            text=text.replace('sizeof(uint16_t)','sizeof(uint32_t)').replace('nBurnBpp = 2;','nBurnBpp = 4;')
            pattern=r'#ifdef FRONTEND_SUPPORTS_RGB565\n\s*enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_RGB565;.*?#endif'
            replacement='''enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_XRGB8888;
   if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt))
      return false;
   if (log_cb) log_cb(RETRO_LOG_INFO, "Native XRGB8888 video enabled.\\n");'''
            text,count=re.subn(pattern,lambda match:replacement,text,flags=re.S)
            if count!=1:raise RuntimeError('Unexpected pixel-format setup: '+core)
            return text
        edit('src/burner/libretro/libretro.cpp',video)
        def palette(text):
            start=text.index('#ifdef FRONTEND_SUPPORTS_RGB565')
            end=text.index('\n#endif',start)+len('\n#endif')
            replacement='''// Native Magic Box surfaces use one 32-bit word per pixel.
#define LIBRETRO_COLOR_CONVERT(r, g, b, a) (0xff000000U | (((unsigned)(r) & 255) << 16) | (((unsigned)(g) & 255) << 8) | ((unsigned)(b) & 255))
#define LIBRETRO_COLOR_CONVERT_SWITCH(r, g, b, a) LIBRETRO_COLOR_CONVERT(r, g, b, a)
#define LIBRETRO_COLOR_15BPP_XBGR(c, unused) (0xff000000U | (((((c) & 31) << 3) | (((c) & 31) >> 2)) << 16) | ((((((c) >> 5) & 31) << 3) | ((((c) >> 5) & 31) >> 2)) << 8) | (((((c) >> 10) & 31) << 3) | ((((c) >> 10) & 31) >> 2)))'''
            return text[:start]+replacement+text[end:]
        edit('src/burner/libretro/burn_libretro_opts.h',palette)
        edit('makefile.libretro',lambda s:s.replace('-O2 -DNDEBUG','-O3 -flto -fno-semantic-interposition -DNDEBUG'))
        if core in ('cps1','cps2'):
            edit('src/burn/burnint.h',lambda s:s.replace('#define PutPix(pPix, c) (*((UINT16*)pPix) = (UINT16)c)','#define PutPix(pPix, c) (*((UINT32*)pPix) = (UINT32)c)'))
            if core == 'cps1':
                edit('src/dep/generated/ctv.h',lambda s:s.replace('#define CU_BPP   (2)','#define CU_BPP   (4)'))
            else:
                edit('src/dep/generated/ctv.h',lambda s:s.replace('UINT16 *)pPix)=(UINT16)c','UINT32 *)pPix)=c').replace('pPix+=2','pPix+=4'))
                # CPS2 bypasses the shared libretro palette macros here.
                edit('src/burn/burn.h',lambda s:re.sub(
                    r'#if defined\(FRONTEND_SUPPORTS_RGB565\)\n#define BurnHighCol.*?\n#endif',
                    '#define BurnHighCol(r, g, b, i) (0xff000000U | (((unsigned)(r) & 255) << 16) | (((unsigned)(g) & 255) << 8) | ((unsigned)(b) & 255))',s,count=1,flags=re.S))
            def plot(text):
                old='''#else
 #error Unsupported CU_BPP
#endif'''
                new='''#elif CU_BPP==4
 #if CU_MASK==1
  #define PLOT { if(*pPixZ < ZValue) { *((UINT32 *)pPix)=c; *pPixZ=ZValue; } }
  #define ADV { pPix+=4; pPixZ++; }
 #else
  #define PLOT { *((UINT32 *)pPix)=c; }
  #define ADV pPix+=4
 #endif
#else
 #error Unsupported CU_BPP
#endif'''
                assert text.count(old)==1
                return text.replace(old,new)
            if core == 'cps1':edit('src/burn/drv/capcom/ctv_do.h',plot)
            path=next((base/'src/burn/drv/capcom').glob('cps_draw.*')).relative_to(base).as_posix()
            def clear(text):
                text,count=re.subn(r'(UINT32 nColour = CpsPal\[[^\n]+?\]) \| CpsPal\[[^\n]+?\] << 16;',r'\1;',text)
                if count!=1:raise RuntimeError('Unexpected CPS clear color: '+core)
                return text.replace('384 * 224 / 16','384 * 224 / 8')
            if core == 'cps1':edit(path,clear)
        patch='Subject: [PATCH] Render native 32-bit game surfaces for the original Duo\nUpstream-Status: Inappropriate [native Magic Box video path]\n\n'
        for relative,(old,new) in changes.items():
            patch+=''.join(difflib.unified_diff(old.splitlines(True),new.splitlines(True),fromfile='a/'+relative,tofile='b/'+relative))
        output=ROOT/'meta-magicbox/recipes-games/fba/files'/('native-video-'+core+'.patch')
        output.write_text(patch)
        print(core,len(changes),'native video inputs patched')

if __name__=='__main__':main()
