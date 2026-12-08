
struct _np2infoex;
typedef struct _np2infoex NP2INFOEX;

struct _np2infoex {
	char cr[4];
	BOOL (*ext)(char *dst, const char *key, int maxlen, NP2INFOEX *ex);
};

#ifdef __cplusplus
extern "C" {
#endif

void np2info(char *dst, const char *src, int maxlen, const NP2INFOEX *ex);

/* M195: labels a frontend knows and the core does not: the emulated model's
 * name (e.g. "PC-8801mkIISR"), its running mode ("V2", "V1S", "N", "V3")
 * and the mode stored for the next reset in that model's labels. NULL or
 * "" for one of them falls back to the core's VA labels. Display only:
 * %EMULATE% writes "emulating <model> <mode> mode", with a parenthesised
 * part of the label moved after "mode" ("V2 (8MHz)" gives "V2 mode
 * (8MHz)"); %Z80MODE% writes the stored mode. The strings are copied. */
void np2info_set_mode_labels(const char *model, const char *running_mode, const char *next_mode);

#ifdef __cplusplus
}
#endif
