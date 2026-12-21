/* SPDX-License-Identifier: MPL-2.0 */
/*
 * productbuild -- Build a macOS flat product/distribution archive (.pkg) (Apple parity).
 *
 * Emits a standard XAR 1.x archive containing:
 *   - Distribution           (installer-gui-script XML, provided or synthesized)
 *   - Resources/             (optional localized welcome/readme/license/assets)
 *   - <Component>.pkg/       (subdirectories with Bom, PackageInfo, Payload, Scripts)
 *   - Optional CMS <x-signature> via OpenSSL 3.5 (--sign / --cert / --key)
 */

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
#include <unistd.h>

enum {
    OPT_PACKAGE = 256,
    OPT_DISTRIBUTION,
    OPT_RESOURCES,
    OPT_PACKAGE_PATH,
    OPT_ROOT,
    OPT_IDENTIFIER,
    OPT_VERSION,
    OPT_SYNTHESIZE,
    OPT_SIGN,
    OPT_CERT,
    OPT_KEY,
};

struct comp_info {
    char *pkg_path;
    char *subpkg_name; /* e.g. "App.pkg" */
    char  identifier[256];
    char  version[128];
    char  install_kb[32];
    char  auth[32];
};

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

static int copy_file_raw(const char *src, const char *dst) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return -1;
    struct stat st;
    fstat(in_fd, &st);
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
    if (out_fd < 0) { close(in_fd); return -1; }
    char buf[65536];
    ssize_t n;
    int rc = 0;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        if (write(out_fd, buf, (size_t)n) != n) { rc = -1; break; }
    }
    close(in_fd);
    close(out_fd);
    return rc;
}

static int copy_dir_rec(const char *src, const char *dst) {
    struct stat st;
    if (lstat(src, &st) < 0) return -1;
    if (S_ISDIR(st.st_mode)) {
        if (mkdir(dst, 0755) < 0 && errno != EEXIST) return -1;
        DIR *d = opendir(src);
        if (!d) return -1;
        struct dirent *de;
        int rc = 0;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;
            char csrc[PATH_MAX], cdst[PATH_MAX];
            snprintf(csrc, sizeof(csrc), "%s/%s", src, de->d_name);
            snprintf(cdst, sizeof(cdst), "%s/%s", dst, de->d_name);
            if (copy_dir_rec(csrc, cdst) != 0) { rc = -1; break; }
        }
        closedir(d);
        return rc;
    } else if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        ssize_t n = readlink(src, target, sizeof(target) - 1);
        if (n < 0) return -1;
        target[n] = '\0';
        unlink(dst);
        return symlink(target, dst);
    } else {
        return copy_file_raw(src, dst);
    }
}

/* Extract a single-component XAR .pkg into dest_dir */
static int unpack_component_pkg(const char *pkg_path, const char *dest_dir) {
    if (mkdir(dest_dir, 0755) < 0 && errno != EEXIST)
        return -1;
    xar_t x = xar_open(pkg_path, READ);
    if (!x) return -1;

    xar_iter_t it = xar_iter_new();
    int rc = 0;
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *rel = xar_get_path(f);
        if (!rel) continue;
        if (rel[0] == '/' || strstr(rel, "..") != NULL) {
            free(rel);
            continue;
        }
        char out[PATH_MAX];
        snprintf(out, sizeof(out), "%s/%s", dest_dir, rel);
        const char *type = NULL;
        xar_prop_get(f, "type", &type);
        if (type && strcmp(type, "directory") == 0) {
            mkdir(out, 0755);
        } else {
            char parent[PATH_MAX];
            snprintf(parent, sizeof(parent), "%s", out);
            char *sl = strrchr(parent, '/');
            if (sl) { *sl = '\0'; mkdir(parent, 0755); }
            if (xar_extract_tofile(x, f, out) != 0)
                rc = -1;
        }
        free(rel);
    }
    xar_iter_free(it);
    xar_close(x);
    return rc;
}

static void extract_xml_attr(const char *xml, const char *attr, char *out, size_t out_sz) {
    char pat[128];
    snprintf(pat, sizeof(pat), "%s=\"", attr);
    const char *p = strstr(xml, pat);
    if (!p) return;
    p += strlen(pat);
    const char *q = strchr(p, '"');
    if (!q) return;
    size_t len = (size_t)(q - p);
    if (len >= out_sz) len = out_sz - 1;
    memcpy(out, p, len);
    out[len] = '\0';
}

static void read_component_pkginfo(struct comp_info *ci, const char *subpkg_dir) {
    strcpy(ci->identifier, "org.edenos.pkg.component");
    strcpy(ci->version, "1.0");
    strcpy(ci->install_kb, "0");
    strcpy(ci->auth, "root");

    char ppath[PATH_MAX];
    snprintf(ppath, sizeof(ppath), "%s/PackageInfo", subpkg_dir);
    FILE *fp = fopen(ppath, "r");
    if (!fp) return;
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';

    extract_xml_attr(buf, "identifier", ci->identifier, sizeof(ci->identifier));
    extract_xml_attr(buf, "version", ci->version, sizeof(ci->version));
    extract_xml_attr(buf, "installKBytes", ci->install_kb, sizeof(ci->install_kb));
    extract_xml_attr(buf, "auth", ci->auth, sizeof(ci->auth));
}

static int xar_add_dir_rec(xar_t x, const char *rel_dir) {
    DIR *d = opendir(rel_dir);
    if (!d) return -1;
    struct dirent *de;
    int rc = 0;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        if (strcmp(rel_dir, ".") == 0)
            snprintf(child, sizeof(child), "%s", de->d_name);
        else
            snprintf(child, sizeof(child), "%s/%s", rel_dir, de->d_name);

        struct stat st;
        if (lstat(child, &st) < 0) continue;
        if (!xar_add(x, child)) {
            rc = -1;
            break;
        }
        if (S_ISDIR(st.st_mode)) {
            if (xar_add_dir_rec(x, child) != 0) {
                rc = -1;
                break;
            }
        }
    }
    closedir(d);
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

static void write_synthesized_dist(FILE *fp, const struct comp_info *comps, size_t ncomps) {
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n");
    fprintf(fp, "<installer-gui-script minSpecVersion=\"1\">\n");
    fprintf(fp, "    <options customize=\"allow\" require-scripts=\"false\" hostArchitectures=\"arm64,x86_64\"/>\n");
    fprintf(fp, "    <choices-outline>\n");
    for (size_t i = 0; i < ncomps; i++) {
        fprintf(fp, "        <line choice=\"choice%zu\"/>\n", i);
    }
    fprintf(fp, "    </choices-outline>\n");
    for (size_t i = 0; i < ncomps; i++) {
        fprintf(fp, "    <choice id=\"choice%zu\" title=\"%s\" visible=\"true\" start_selected=\"true\">\n",
                i, comps[i].identifier);
        fprintf(fp, "        <pkg-ref id=\"%s\"/>\n", comps[i].identifier);
        fprintf(fp, "    </choice>\n");
        fprintf(fp, "    <pkg-ref id=\"%s\" version=\"%s\" installKBytes=\"%s\" auth=\"%s\">#%s</pkg-ref>\n",
                comps[i].identifier, comps[i].version, comps[i].install_kb,
                comps[i].auth, comps[i].subpkg_name);
    }
    fprintf(fp, "</installer-gui-script>\n");
}

static void usage(void) {
    fprintf(stderr,
        "usage: productbuild [--distribution <xml>] [--resources <dir>]\n"
        "                    [--package <pkg>]... [--package-path <dir>]\n"
        "                    [--root <dir> <install-path>] [--identifier <id>] [--version <ver>]\n"
        "                    [--synthesize] [--sign <identity>] [--cert <pem> --key <pem>]\n"
        "                    <output.pkg>\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    static const struct option longopts[] = {
        { "package",      required_argument, NULL, OPT_PACKAGE },
        { "distribution", required_argument, NULL, OPT_DISTRIBUTION },
        { "resources",    required_argument, NULL, OPT_RESOURCES },
        { "package-path", required_argument, NULL, OPT_PACKAGE_PATH },
        { "root",         required_argument, NULL, OPT_ROOT },
        { "identifier",   required_argument, NULL, OPT_IDENTIFIER },
        { "version",      required_argument, NULL, OPT_VERSION },
        { "synthesize",   no_argument,       NULL, OPT_SYNTHESIZE },
        { "sign",         required_argument, NULL, OPT_SIGN },
        { "cert",         required_argument, NULL, OPT_CERT },
        { "key",          required_argument, NULL, OPT_KEY },
        { "help",         no_argument,       NULL, 'h' },
        { NULL,           0,                 NULL, 0 }
    };

    const char *packages[64];
    size_t npkgs = 0;
    const char *dist_xml = NULL;
    const char *resources_dir = NULL;
    const char *pkg_search_dir = NULL;
    const char *root_dir = NULL;
    const char *identifier = "org.edenos.product";
    const char *version = "1.0";
    const char *sign_id = NULL;
    const char *cert_path = NULL;
    const char *key_path = NULL;
    bool synthesize_only = false;

    int ch;
    while ((ch = getopt_long(argc, argv, "h", longopts, NULL)) != -1) {
        switch (ch) {
        case OPT_PACKAGE:
            if (npkgs < 64) packages[npkgs++] = optarg;
            break;
        case OPT_DISTRIBUTION: dist_xml = optarg; break;
        case OPT_RESOURCES: resources_dir = optarg; break;
        case OPT_PACKAGE_PATH: pkg_search_dir = optarg; break;
        case OPT_ROOT: root_dir = optarg; break;
        case OPT_IDENTIFIER: identifier = optarg; break;
        case OPT_VERSION: version = optarg; break;
        case OPT_SYNTHESIZE: synthesize_only = true; break;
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

    const char *root_install_loc = "/";
    const char *out_pkg = NULL;
    if (root_dir && argc == 2) {
        root_install_loc = argv[0];
        out_pkg = argv[1];
    } else if (argc == 1) {
        out_pkg = argv[0];
    } else {
        usage();
    }

    char stage_dir[] = "/tmp/productbuild_stage_XXXXXX";
    if (!mkdtemp(stage_dir))
        err(1, "mkdtemp");

    /* If --root was specified, build a temporary component .pkg via pkgbuild */
    char tmp_root_pkg[PATH_MAX];
    if (root_dir) {
        snprintf(tmp_root_pkg, sizeof(tmp_root_pkg), "%s/Component.pkg.tmp", stage_dir);
        char cmd[PATH_MAX * 3];
        snprintf(cmd, sizeof(cmd),
                 "/usr/bin/pkgbuild --root '%s' --identifier '%s' --version '%s' --install-location '%s' '%s'",
                 root_dir, identifier, version, root_install_loc, tmp_root_pkg);
        if (system(cmd) != 0) {
            rm_rf_dir(stage_dir);
            errx(1, "pkgbuild failed for --root %s", root_dir);
        }
        if (npkgs < 64) packages[npkgs++] = tmp_root_pkg;
    }

    /* If --package-path was given and no --package args, discover *.pkg files referenced in Distribution */
    char discovered[64][PATH_MAX];
    size_t ndisc = 0;
    if (pkg_search_dir && npkgs == 0) {
        DIR *d = opendir(pkg_search_dir);
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL && npkgs < 64 && ndisc < 64) {
                size_t len = strlen(de->d_name);
                if (len > 4 && strcmp(de->d_name + len - 4, ".pkg") == 0) {
                    snprintf(discovered[ndisc], sizeof(discovered[ndisc]), "%s/%s", pkg_search_dir, de->d_name);
                    packages[npkgs++] = discovered[ndisc++];
                }
            }
            closedir(d);
        }
    }

    /* Unpack each component .pkg into stage_dir/<SubPkg>.pkg/ */
    struct comp_info comps[64];
    memset(comps, 0, sizeof(comps));
    for (size_t i = 0; i < npkgs; i++) {
        char copy[PATH_MAX];
        snprintf(copy, sizeof(copy), "%s", packages[i]);
        char *base = basename(copy);
        /* Strip trailing .tmp if from --root */
        char subname[PATH_MAX];
        snprintf(subname, sizeof(subname), "%s", base);
        size_t slen = strlen(subname);
        if (slen > 4 && strcmp(subname + slen - 4, ".tmp") == 0)
            subname[slen - 4] = '\0';

        comps[i].pkg_path = strdup(packages[i]);
        comps[i].subpkg_name = strdup(subname);

        char sub_dir[PATH_MAX];
        snprintf(sub_dir, sizeof(sub_dir), "%s/%s", stage_dir, subname);
        if (unpack_component_pkg(packages[i], sub_dir) != 0) {
            rm_rf_dir(stage_dir);
            errx(1, "failed to unpack component package %s", packages[i]);
        }
        read_component_pkginfo(&comps[i], sub_dir);
    }

    if (synthesize_only) {
        FILE *dfp = fopen(out_pkg, "w");
        if (!dfp) { rm_rf_dir(stage_dir); err(1, "fopen %s", out_pkg); }
        write_synthesized_dist(dfp, comps, npkgs);
        fclose(dfp);
        rm_rf_dir(stage_dir);
        printf("productbuild: Wrote synthesized distribution to %s\n", out_pkg);
        return 0;
    }

    /* Stage Distribution XML */
    char dist_dst[PATH_MAX];
    snprintf(dist_dst, sizeof(dist_dst), "%s/Distribution", stage_dir);
    if (dist_xml) {
        if (copy_file_raw(dist_xml, dist_dst) != 0) {
            rm_rf_dir(stage_dir);
            err(1, "failed to copy distribution %s", dist_xml);
        }
    } else {
        FILE *dfp = fopen(dist_dst, "w");
        if (!dfp) { rm_rf_dir(stage_dir); err(1, "fopen Distribution"); }
        write_synthesized_dist(dfp, comps, npkgs);
        fclose(dfp);
    }

    /* Stage Resources/ if provided */
    if (resources_dir) {
        char res_dst[PATH_MAX];
        snprintf(res_dst, sizeof(res_dst), "%s/Resources", stage_dir);
        if (copy_dir_rec(resources_dir, res_dst) != 0) {
            rm_rf_dir(stage_dir);
            err(1, "failed to copy resources %s", resources_dir);
        }
    }

    /* Remove temporary root pkg file before archiving stage_dir */
    if (root_dir)
        unlink(tmp_root_pkg);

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
        errx(1, "failed to create product XAR %s", abs_out);
    }
    xar_opt_set(x, XAR_OPT_TOCCKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_FILECKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_COMPRESSION, XAR_OPT_VAL_NONE);

    /* Optional CMS signing via OpenSSL 3.5 */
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
    } else if (sign_id) {
        FILE *sfp = fopen(sign_id, "r");
        if (sfp) {
            sctx.cert = PEM_read_X509(sfp, NULL, NULL, NULL);
            rewind(sfp);
            sctx.pkey = PEM_read_PrivateKey(sfp, NULL, NULL, NULL);
            fclose(sfp);
        }
    }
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

    if (chdir(stage_dir) != 0) {
        xar_close(x);
        rm_rf_dir(stage_dir);
        err(1, "chdir %s", stage_dir);
    }

    if (xar_add_dir_rec(x, ".") != 0) {
        xar_close(x);
        rm_rf_dir(stage_dir);
        errx(1, "failed to archive product contents");
    }

    int close_rc = xar_close(x);
    if (sctx.cert) X509_free(sctx.cert);
    if (sctx.pkey) EVP_PKEY_free(sctx.pkey);
    for (size_t i = 0; i < npkgs; i++) {
        free(comps[i].pkg_path);
        free(comps[i].subpkg_name);
    }
    rm_rf_dir(stage_dir);

    if (close_rc != 0)
        errx(1, "xar_close failed for %s", abs_out);

    printf("productbuild: Wrote product to %s\n", out_pkg);
    return 0;
}
