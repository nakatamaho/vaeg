
#ifdef __cplusplus
extern "C" {
#endif

extern BYTE textraster[];
extern BYTE textcolorraster[];
extern BYTE textbasecolorraster[]; /* foreground before reverse, for hidden N80 text */

void maketextva_initialize(void);
void maketextva(void);

/* The TSP's EMUL command: the uPD3301 attribute state starts white. */
void maketextva_3301_reset(void);
void maketextva_skip_frame(void);
void maketextva_begin(BOOL *scrn200);
void maketextva_raster(void);
void maketextva_blankraster(void);
UINT32 maketextva_bytelocal(UINT32 local);
BOOL maketextva_bytelocal_usable(UINT32 local);
const BYTE *maketextva_3301_text(UINT row);
void maketextva_decode_reset(void);
void maketextva_decode_attr(UINT mode, BYTE attr, BYTE frame_bg, BYTE *bg, BYTE *fg, BYTE *flags);

#ifdef __cplusplus
}
#endif
