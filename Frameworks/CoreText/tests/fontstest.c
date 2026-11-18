/* fontstest: fontconfig finds fonts in the guest. Prints FONTS-OK <n> <family>. */
#include <stdio.h>
#include <fontconfig/fontconfig.h>

int main(void)
{
	FcConfig *cfg = FcInitLoadConfigAndFonts();
	FcPattern *pat = FcPatternCreate();
	FcObjectSet *os = FcObjectSetBuild(FC_FAMILY, FC_FILE, (char *)0);
	FcFontSet *fs;
	FcChar8 *fam = NULL;

	if (!cfg) { printf("FONTS-FAIL no config\n"); return 1; }
	fs = FcFontList(cfg, pat, os);
	if (!fs || fs->nfont == 0) { printf("FONTS-FAIL 0 fonts\n"); return 1; }
	FcPatternGetString(fs->fonts[0], FC_FAMILY, 0, &fam);
	printf("FONTS-OK %d %s\n", fs->nfont, fam ? (char *)fam : "?");
	return 0;
}
