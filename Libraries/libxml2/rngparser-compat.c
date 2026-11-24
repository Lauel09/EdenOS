/* ravynOS build compat for Apple open-source libxml2 2.9.13.
 *
 * Apple's published source references xmlConvertCRNG_topLevel() from
 * rngparser.c but does not ship its definition (it is produced by Apple's
 * internal generator and is absent from both Pregenerated/ and libxml2.exp /
 * libxml2.2.tbd, so it is not part of the public ABI).  libxml2 upstream
 * spells the generated entry point xmlParseCRNG_topLevelBody(); this stub
 * keeps the internal xmlConvertCRNG() path from failing to link.  No exported
 * symbol is added.
 */
void
xmlConvertCRNG_topLevel(void *ctxt)
{
	(void)ctxt;
}
