/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pkgbuild -- Build a macOS flat component package (.pkg) (Apple parity).
 *
 * Emits a standard XAR 1.x archive containing:
 *   - Bom          (Apple BOMStore via /usr/lib/libbom.dylib)
 *   - PackageInfo  (XML metadata)
 *   - Payload      (streaming pbzx+xz CPIO odc for --compression latest,
 *                   or gzip CPIO odc for --compression legacy)
 *   - Scripts      (optional gzipped CPIO odc of --scripts directory)
 *   - Optional CMS <x-signature> via OpenSSL 3.5 (--sign / --cert / --key)
 */

#include "pbzx.h"

#include <archive.h>
#include <archive_entry.h>
#include <bom/bom.h>
#include <bom/bom_paths.h>
#include <xar/xar.h>

#include <openssl/bio.h>
#include <openssl/cms.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <libgen.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

enum {
    OPT_ROOT = 256,
    OPT_IDENTIFIER,
    OPT_VERSION,
    OPT_INSTALL_LOC,
    OPT_SCRIPTS,
    OPT_COMPONENT,
    OPT_COMPONENT_PLIST,
    OPT_NOPAYLOAD,
    OPT_OWNERSHIP,
    OPT_COMPRESSION,
    OPT_SIGN,
    OPT_CERT,
    OPT_KEY,
};

struct pkg_stats {
    uint64_t num_files;
    uint64_t total_bytes;
};

/* Hardlink tracker for CPIO odc creation */
struct hl_rec {
    dev_t dev;
    ino_t ino;
    char *rel;
};
struct hl_vec {
    struct hl_rec *items;
    size_t count, cap;
};

static const char *hl_find_or_add(struct hl_vec *v, dev_t dev, ino_t ino, const char *rel) {
    for (size_t i = 0; i < v->count; i++) {
        if (v->items[i].dev == dev && v->items[i].ino == ino)
            return v->items[i].rel;
    }
    if (v->count == v->cap) {
        size_t nc = v->cap ? v->cap * 2 : 32;
        struct hl_rec *p = realloc(v->items, nc * sizeof(*p));
        if (!p) return NULL;
        v->items = p;
        v->cap = nc;
    }
    v->items[v->count].dev = dev;
    v->items[v->count].ino = ino;
    v->items[v->count].rel = strdup(rel);
    v->count++;
    return NULL;
}

static void hl_vec_free(struct hl_vec *v) {
    for (size_t i = 0; i < v->count; i++)
        free(v->items[i].rel);
    free(v->items);
    memset(v, 0, sizeof(*v));
}

static int cpio_add_tree(struct archive *a, const char *fs_path, const char *rel,
                         bool override_owner, struct hl_vec *hl, struct pkg_stats *stats) {
    struct stat st;
    if (lstat(fs_path, &st) < 0) {
        warn("%s", fs_path);
        return -1;
    }

    struct archive_entry *e = archive_entry_new();
    archive_entry_set_pathname(e, rel);
    archive_entry_copy_stat(e, &st);
    if (override_owner) {
        archive_entry_set_uid(e, 0);
        archive_entry_set_gid(e, 0);
    }

    const char *hl_target = NULL;
    if (S_ISREG(st.st_mode) && st.st_nlink > 1)
        hl_target = hl_find_or_add(hl, st.st_dev, st.st_ino, rel);

    if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        ssize_t n = readlink(fs_path, target, sizeof(target) - 1);
        if (n < 0) n = 0;
        target[n] = '\0';
        archive_entry_set_symlink(e, target);
        archive_entry_set_size(e, 0);
    } else if (hl_target) {
        archive_entry_set_hardlink(e, hl_target);
        archive_entry_set_size(e, 0);
    } else if (S_ISDIR(st.st_mode)) {
        archive_entry_set_size(e, 0);
    }

    if (stats) {
        stats->num_files++;
        if (S_ISREG(st.st_mode) && !hl_target)
            stats->total_bytes += (uint64_t)st.st_size;
    }

    if (archive_write_header(a, e) != ARCHIVE_OK) {
        warnx("cpio header %s: %s", rel, archive_error_string(a));
        archive_entry_free(e);
        return -1;
    }

    if (S_ISREG(st.st_mode) && !hl_target) {
        int fd = open(fs_path, O_RDONLY);
        if (fd < 0) { warn("%s", fs_path); archive_entry_free(e); return -1; }
        char buf[65536];
        ssize_t n;
        while ((n = read(fd, buf, sizeof(buf))) > 0) {
            if (archive_write_data(a, buf, (size_t)n) < 0) {
                warnx("cpio write %s: %s", rel, archive_error_string(a));
                close(fd);
                archive_entry_free(e);
                return -1;
            }
        }
        close(fd);
    }
    archive_write_finish_entry(a);
    archive_entry_free(e);

    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(fs_path);
        if (!d) { warn("%s", fs_path); return -1; }
        struct dirent *de;
        int rc = 0;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;
            char cpath[PATH_MAX], crel[PATH_MAX];
            snprintf(cpath, sizeof(cpath), "%s/%s", fs_path, de->d_name);
            snprintf(crel, sizeof(crel), "%s/%s", rel, de->d_name);
            if (cpio_add_tree(a, cpath, crel, override_owner, hl, stats) != 0) {
                rc = -1;
                break;
            }
        }
        closedir(d);
        return rc;
    }
    return 0;
}

static int create_cpio_archive(const char *root_dir, const char *out_path,
                               bool gzip_filter, bool override_owner,
                               struct pkg_stats *stats) {
    struct archive *a = archive_write_new();
    if (!a) return -1;
    archive_write_set_format_cpio(a); /* odc format matching Apple pkgbuild */
    if (gzip_filter)
        archive_write_add_filter_gzip(a);
    if (archive_write_open_filename(a, out_path) != ARCHIVE_OK) {
        warnx("cpio open %s: %s", out_path, archive_error_string(a));
        archive_write_free(a);
        return -1;
    }

    struct hl_vec hl;
    memset(&hl, 0, sizeof(hl));
    int rc = cpio_add_tree(a, root_dir, ".", override_owner, &hl, stats);
    hl_vec_free(&hl);

    archive_write_close(a);
    archive_write_free(a);
    return rc;
}

/* OpenSSL 3.5 CMS signer callback for libxar */
struct cms_sign_ctx {
    X509     *cert;
    EVP_PKEY *pkey;
    size_t    sig_max_len;
};

static int32_t cms_signer_cb(xar_signature_t sig, void *context,
                             uint8_t *data, uint32_t length,
                             uint8_t **signed_data, uint32_t *signed_length) {
    (void)sig;
    struct cms_sign_ctx *sc = (struct cms_sign_ctx *)context;
    BIO *in = BIO_new_mem_buf(data, (int)length);
    if (!in) return -1;

    CMS_ContentInfo *cms = CMS_sign(sc->cert, sc->pkey, NULL, in,
                                    CMS_DETACHED | CMS_BINARY | CMS_NOSMIMECAP);
    BIO_free(in);
    if (!cms) return -1;

    int der_len = i2d_CMS_ContentInfo(cms, NULL);
    if (der_len <= 0 || (size_t)der_len > sc->sig_max_len) {
        CMS_ContentInfo_free(cms);
        return -1;
    }
    uint8_t *buf = calloc(1, sc->sig_max_len);
    unsigned char *p = buf;
    i2d_CMS_ContentInfo(cms, &p);
    CMS_ContentInfo_free(cms);

    *signed_data = buf;
    *signed_length = (uint32_t)der_len;
    return 0;
}

static void xml_escape_write(FILE *fp, const char *s) {
    for (; s && *s; s++) {
        switch (*s) {
        case '&': fputs("&amp;", fp); break;
        case '<': fputs("&lt;", fp); break;
        case '>': fputs("&gt;", fp); break;
        case '"': fputs("&quot;", fp); break;
        default: fputc(*s, fp); break;
        }
    }
}

static void rm_rf_dir(const char *path) {
    struct stat st;
    if (lstat(path, &st) < 0) return;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                    continue;
                char child[PATH_MAX];
                snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
                rm_rf_dir(child);
            }
            closedir(d);
        }
        rmdir(path);
    } else {
        unlink(path);
    }
}

static void usage(void) {
    fprintf(stderr,
        "usage: pkgbuild --root <dir> --identifier <id> --version <ver>\n"
        "                [--install-location <path>] [--scripts <dir>]\n"
        "                [--component <bundle>] [--nopayload]\n"
        "                [--ownership recommended|preserve|preserve-other]\n"
        "                [--compression latest|legacy]\n"
        "                [--sign <identity>] [--cert <pem> --key <pem>]\n"
        "                <output.pkg>\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    static const struct option longopts[] = {
        { "root",             required_argument, NULL, OPT_ROOT },
        { "identifier",       required_argument, NULL, OPT_IDENTIFIER },
        { "version",          required_argument, NULL, OPT_VERSION },
        { "install-location", required_argument, NULL, OPT_INSTALL_LOC },
        { "scripts",          required_argument, NULL, OPT_SCRIPTS },
        { "component",        required_argument, NULL, OPT_COMPONENT },
        { "component-plist",  required_argument, NULL, OPT_COMPONENT_PLIST },
        { "nopayload",        no_argument,       NULL, OPT_NOPAYLOAD },
        { "ownership",        required_argument, NULL, OPT_OWNERSHIP },
        { "compression",      required_argument, NULL, OPT_COMPRESSION },
        { "sign",             required_argument, NULL, OPT_SIGN },
        { "cert",             required_argument, NULL, OPT_CERT },
        { "key",              required_argument, NULL, OPT_KEY },
        { "help",             no_argument,       NULL, 'h' },
        { NULL,               0,                 NULL, 0 }
    };

    const char *root_dir = NULL;
    const char *component_path = NULL;
    const char *identifier = NULL;
    const char *version = "1.0";
    const char *install_loc = "/";
    const char *scripts_dir = NULL;
    const char *ownership = "recommended";
    const char *compression = "latest";
    const char *sign_id = NULL;
    const char *cert_path = NULL;
    const char *key_path = NULL;
    bool nopayload = false;

    int ch;
    while ((ch = getopt_long(argc, argv, "h", longopts, NULL)) != -1) {
        switch (ch) {
        case OPT_ROOT: root_dir = optarg; break;
        case OPT_IDENTIFIER: identifier = optarg; break;
        case OPT_VERSION: version = optarg; break;
        case OPT_INSTALL_LOC: install_loc = optarg; break;
        case OPT_SCRIPTS: scripts_dir = optarg; break;
        case OPT_COMPONENT: component_path = optarg; break;
        case OPT_COMPONENT_PLIST: break;
        case OPT_NOPAYLOAD: nopayload = true; break;
        case OPT_OWNERSHIP: ownership = optarg; break;
        case OPT_COMPRESSION: compression = optarg; break;
        case OPT_SIGN: sign_id = optarg; break;
        case OPT_CERT: cert_path = optarg; break;
        case OPT_KEY: key_path = optarg; break;
        case 'h':
        default:
            usage();
        }
    }

    argc -= optind;
    argv += optind;
    if (argc != 1)
        usage();
    const char *out_pkg = argv[0];

    if (!identifier)
        errx(1, "--identifier is required");
    if (!nopayload && !root_dir && !component_path)
        errx(1, "--root, --component, or --nopayload is required");

    char stage_dir[] = "/tmp/pkgbuild_stage_XXXXXX";
    if (!mkdtemp(stage_dir))
        err(1, "mkdtemp");

    /* If --component <bundle> was given, stage it inside a temp root dir */
    char comp_root[PATH_MAX];
    const char *effective_root = root_dir;
    if (!nopayload && !effective_root && component_path) {
        snprintf(comp_root, sizeof(comp_root), "%s/comp_root", stage_dir);
        mkdir(comp_root, 0755);
        char copy_arg[PATH_MAX];
        snprintf(copy_arg, sizeof(copy_arg), "%s", component_path);
        char dst_bundle[PATH_MAX];
        snprintf(dst_bundle, sizeof(dst_bundle), "%s/%s", comp_root, basename(copy_arg));
        char cmd[PATH_MAX * 2 + 64];
        snprintf(cmd, sizeof(cmd), "/usr/bin/ditto '%s' '%s'", component_path, dst_bundle);
        if (system(cmd) != 0) {
            rm_rf_dir(stage_dir);
            errx(1, "failed to stage component %s", component_path);
        }
        effective_root = comp_root;
    }

    bool use_pbzx = (strcmp(compression, "legacy") != 0);
    bool override_owner = (strcmp(ownership, "recommended") == 0);

    struct pkg_stats stats;
    memset(&stats, 0, sizeof(stats));

    char bom_path[PATH_MAX], payload_path[PATH_MAX], scripts_path[PATH_MAX], pkginfo_path[PATH_MAX];
    snprintf(bom_path, sizeof(bom_path), "%s/Bom", stage_dir);
    snprintf(payload_path, sizeof(payload_path), "%s/Payload", stage_dir);
    snprintf(scripts_path, sizeof(scripts_path), "%s/Scripts", stage_dir);
    snprintf(pkginfo_path, sizeof(pkginfo_path), "%s/PackageInfo", stage_dir);

    if (!nopayload) {
        /* 1. Generate Apple BOMStore via libbom.dylib */
        struct bom_create_opts bopts;
        memset(&bopts, 0, sizeof(bopts));
        if (override_owner) {
            bopts.override_uid = true; bopts.uid = 0;
            bopts.override_gid = true; bopts.gid = 0;
        }
        if (bom_create_from_dir(effective_root, bom_path, &bopts) != 0) {
            rm_rf_dir(stage_dir);
            err(1, "failed to create Bom from %s", effective_root);
        }

        /* 2. Generate Payload (pbzx+xz or gzip CPIO odc) */
        if (use_pbzx) {
            char raw_cpio[PATH_MAX];
            snprintf(raw_cpio, sizeof(raw_cpio), "%s/Payload.cpio", stage_dir);
            if (create_cpio_archive(effective_root, raw_cpio, false, override_owner, &stats) != 0) {
                rm_rf_dir(stage_dir);
                errx(1, "failed to create CPIO payload");
            }
            if (pbzx_encode_file(raw_cpio, payload_path) != 0) {
                rm_rf_dir(stage_dir);
                errx(1, "failed to pbzx-encode Payload");
            }
            unlink(raw_cpio);
        } else {
            if (create_cpio_archive(effective_root, payload_path, true, override_owner, &stats) != 0) {
                rm_rf_dir(stage_dir);
                errx(1, "failed to create gzip CPIO payload");
            }
        }
    }

    /* 3. Optional Scripts archive (gzipped CPIO odc) */
    bool has_preinstall = false, has_postinstall = false;
    if (scripts_dir) {
        if (create_cpio_archive(scripts_dir, scripts_path, true, false, NULL) != 0) {
            rm_rf_dir(stage_dir);
            errx(1, "failed to create Scripts archive from %s", scripts_dir);
        }
        char sp[PATH_MAX];
        struct stat st;
        snprintf(sp, sizeof(sp), "%s/preinstall", scripts_dir);
        if (stat(sp, &st) == 0) has_preinstall = true;
        snprintf(sp, sizeof(sp), "%s/postinstall", scripts_dir);
        if (stat(sp, &st) == 0) has_postinstall = true;
    }

    /* 4. Emit PackageInfo XML */
    FILE *pfp = fopen(pkginfo_path, "w");
    if (!pfp) { rm_rf_dir(stage_dir); err(1, "fopen PackageInfo"); }
    uint64_t kb = (stats.total_bytes + 1023ULL) / 1024ULL;
    fprintf(pfp, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n");
    fprintf(pfp, "<pkg-info overwrite-permissions=\"true\" relocatable=\"false\" identifier=\"");
    xml_escape_write(pfp, identifier);
    fprintf(pfp, "\" postinstall-action=\"none\" version=\"");
    xml_escape_write(pfp, version);
    fprintf(pfp, "\" format-version=\"2\" generator-version=\"EdenOS-pkgbuild-1.0\" install-location=\"");
    xml_escape_write(pfp, install_loc);
    fprintf(pfp, "\" auth=\"root\">\n");
    if (!nopayload) {
        fprintf(pfp, "    <payload numberOfFiles=\"%llu\" installKBytes=\"%llu\"/>\n",
                (unsigned long long)stats.num_files, (unsigned long long)kb);
    }
    if (scripts_dir) {
        fprintf(pfp, "    <scripts>\n");
        if (has_preinstall)
            fprintf(pfp, "        <preinstall file=\"./preinstall\"/>\n");
        if (has_postinstall)
            fprintf(pfp, "        <postinstall file=\"./postinstall\"/>\n");
        fprintf(pfp, "    </scripts>\n");
    }
    fprintf(pfp, "</pkg-info>\n");
    fclose(pfp);

    /* 5. Assemble XAR flat component .pkg via libxar.1.dylib */
    char abs_out[PATH_MAX];
    if (out_pkg[0] == '/') {
        snprintf(abs_out, sizeof(abs_out), "%s", out_pkg);
    } else {
        char cwd[PATH_MAX];
        if (!getcwd(cwd, sizeof(cwd))) strcpy(cwd, ".");
        snprintf(abs_out, sizeof(abs_out), "%s/%s", cwd, out_pkg);
    }

    xar_t x = xar_open(abs_out, WRITE);
    if (!x) {
        rm_rf_dir(stage_dir);
        errx(1, "failed to create XAR archive %s", abs_out);
    }
    xar_opt_set(x, XAR_OPT_TOCCKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_FILECKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_COMPRESSION, XAR_OPT_VAL_NONE);

    /* Optional CMS signature via OpenSSL 3.5 */
    struct cms_sign_ctx sctx;
    memset(&sctx, 0, sizeof(sctx));
    if (cert_path && key_path) {
        FILE *cfp = fopen(cert_path, "r");
        FILE *kfp = fopen(key_path, "r");
        if (cfp && kfp) {
            sctx.cert = PEM_read_X509(cfp, NULL, NULL, NULL);
            sctx.pkey = PEM_read_PrivateKey(kfp, NULL, NULL, NULL);
        }
        if (cfp) fclose(cfp);
        if (kfp) fclose(kfp);
        if (!sctx.cert || !sctx.pkey) {
            xar_close(x);
            rm_rf_dir(stage_dir);
            errx(1, "failed to load --cert/--key PEM files");
        }
        /* Pre-measure CMS size on dummy 32-byte digest */
        uint8_t dummy[32] = {0};
        BIO *dbio = BIO_new_mem_buf(dummy, sizeof(dummy));
        CMS_ContentInfo *dcms = CMS_sign(sctx.cert, sctx.pkey, NULL, dbio,
                                         CMS_DETACHED | CMS_BINARY | CMS_NOSMIMECAP);
        BIO_free(dbio);
        int est = dcms ? i2d_CMS_ContentInfo(dcms, NULL) : 0;
        if (dcms) CMS_ContentInfo_free(dcms);
        if (est > 0) {
            sctx.sig_max_len = (size_t)est + 64;
            xar_signature_t xsig = xar_signature_new_extended(
                x, "CMS", (int32_t)sctx.sig_max_len, cms_signer_cb, &sctx);
            if (xsig) {
                int clen = i2d_X509(sctx.cert, NULL);
                if (clen > 0) {
                    unsigned char *cder = malloc((size_t)clen);
                    unsigned char *cp = cder;
                    i2d_X509(sctx.cert, &cp);
                    xar_signature_add_x509certificate(xsig, cder, (uint32_t)clen);
                    free(cder);
                }
            }
        }
    } else if (sign_id) {
        /* If --sign points to a combined PEM file (cert+key), load it directly */
        FILE *sfp = fopen(sign_id, "r");
        if (sfp) {
            sctx.cert = PEM_read_X509(sfp, NULL, NULL, NULL);
            rewind(sfp);
            sctx.pkey = PEM_read_PrivateKey(sfp, NULL, NULL, NULL);
            fclose(sfp);
            if (sctx.cert && sctx.pkey) {
                uint8_t dummy[32] = {0};
                BIO *dbio = BIO_new_mem_buf(dummy, sizeof(dummy));
                CMS_ContentInfo *dcms = CMS_sign(sctx.cert, sctx.pkey, NULL, dbio,
                                                 CMS_DETACHED | CMS_BINARY | CMS_NOSMIMECAP);
                BIO_free(dbio);
                int est = dcms ? i2d_CMS_ContentInfo(dcms, NULL) : 0;
                if (dcms) CMS_ContentInfo_free(dcms);
                if (est > 0) {
                    sctx.sig_max_len = (size_t)est + 64;
                    xar_signature_t xsig = xar_signature_new_extended(
                        x, "CMS", (int32_t)sctx.sig_max_len, cms_signer_cb, &sctx);
                    if (xsig) {
                        int clen = i2d_X509(sctx.cert, NULL);
                        if (clen > 0) {
                            unsigned char *cder = malloc((size_t)clen);
                            unsigned char *cp = cder;
                            i2d_X509(sctx.cert, &cp);
                            xar_signature_add_x509certificate(xsig, cder, (uint32_t)clen);
                            free(cder);
                        }
                    }
                }
            }
        }
    }

    if (chdir(stage_dir) != 0) {
        xar_close(x);
        rm_rf_dir(stage_dir);
        err(1, "chdir %s", stage_dir);
    }

    if (!nopayload) {
        if (!xar_add(x, "Bom") || !xar_add(x, "Payload")) {
            xar_close(x);
            rm_rf_dir(stage_dir);
            errx(1, "failed to add Bom/Payload to XAR");
        }
    }
    if (!xar_add(x, "PackageInfo")) {
        xar_close(x);
        rm_rf_dir(stage_dir);
        errx(1, "failed to add PackageInfo to XAR");
    }
    if (scripts_dir) {
        if (!xar_add(x, "Scripts")) {
            xar_close(x);
            rm_rf_dir(stage_dir);
            errx(1, "failed to add Scripts to XAR");
        }
    }

    int close_rc = xar_close(x);
    if (sctx.cert) X509_free(sctx.cert);
    if (sctx.pkey) EVP_PKEY_free(sctx.pkey);
    rm_rf_dir(stage_dir);

    if (close_rc != 0)
        errx(1, "xar_close failed for %s", abs_out);

    printf("pkgbuild: Wrote package to %s\n", out_pkg);
    return 0;
}
