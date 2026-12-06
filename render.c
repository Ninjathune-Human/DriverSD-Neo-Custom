/* render.c - dessin GDI sur DIB 32 bits, mise a l'echelle et encodage JPEG avec WIC. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <wincodec.h>
#include <shobjidl.h>
#include <math.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"
#include "usage.h"
#include "winutil.h"
#include "b64.h"

static IWICImagingFactory *wic;
static int com_ok;

int render_init(void)
{
    HRESULT hr;
    if (wic) return 0;
    hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    com_ok = SUCCEEDED(hr);
    hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                          &IID_IWICImagingFactory, (void **)&wic);
    return SUCCEEDED(hr) ? 0 : -1;
}

void render_shutdown(void)
{
    if (wic) IWICImagingFactory_Release(wic);
    wic = NULL;
    if (com_ok) CoUninitialize();
    com_ok = 0;
}

/* ---------- surfaces ---------- */

typedef struct {
    HDC dc;
    HBITMAP bmp, old;
    unsigned char *px;   /* BGRA, ligne par ligne depuis le haut */
    int w, h;
} surface;

static int surf_open(surface *s, int w, int h)
{
    BITMAPINFO bi;
    void *bits = NULL;
    memset(s, 0, sizeof *s);
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    s->dc = CreateCompatibleDC(NULL);
    s->bmp = CreateDIBSection(s->dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!s->dc || !s->bmp) return -1;
    s->old = (HBITMAP)SelectObject(s->dc, s->bmp);
    s->px = (unsigned char *)bits;
    s->w = w;
    s->h = h;
    memset(s->px, 0, (size_t)w * h * 4);
    return 0;
}

static void surf_close(surface *s)
{
    if (s->dc && s->old) SelectObject(s->dc, s->old);
    if (s->bmp) DeleteObject(s->bmp);
    if (s->dc) DeleteDC(s->dc);
    memset(s, 0, sizeof *s);
}

static void fill_rect(surface *s, int x0, int y0, int x1, int y1, COLORREF c)
{
    int x, y;
    for (y = y0 < 0 ? 0 : y0; y < y1 && y < s->h; y++)
        for (x = x0 < 0 ? 0 : x0; x < x1 && x < s->w; x++) {
            unsigned char *p = s->px + ((size_t)y * s->w + x) * 4;
            p[0] = GetBValue(c); p[1] = GetGValue(c); p[2] = GetRValue(c); p[3] = 255;
        }
}

/* Disque lisse (couverture estimee par la distance au bord). */
static void disc(surface *s, double cx, double cy, double r, COLORREF c)
{
    int x, y;
    for (y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
        for (x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            double d, a;
            unsigned char *p;
            if (x < 0 || y < 0 || x >= s->w || y >= s->h) continue;
            d = sqrt((x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy));
            a = r + 0.5 - d;
            if (a <= 0) continue;
            if (a > 1) a = 1;
            p = s->px + ((size_t)y * s->w + x) * 4;
            p[0] = (unsigned char)(p[0] * (1 - a) + GetBValue(c) * a);
            p[1] = (unsigned char)(p[1] * (1 - a) + GetGValue(c) * a);
            p[2] = (unsigned char)(p[2] * (1 - a) + GetRValue(c) * a);
        }
}

static void text(surface *s, const wchar_t *t, int px, int weight, COLORREF c, RECT r, UINT fmt)
{
    HFONT f = CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT old = (HFONT)SelectObject(s->dc, f);
    GdiFlush();
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, c);
    DrawTextW(s->dc, t, -1, &r, fmt | DT_NOPREFIX);
    GdiFlush();
    SelectObject(s->dc, old);
    DeleteObject(f);
}

static void utext(surface *s, const char *u8, int px, int weight, COLORREF c, RECT r, UINT fmt)
{
    wchar_t *w = u8_to_w(u8);
    if (w) { text(s, w, px, weight, c, r, fmt); free(w); }
}

/* Mise a l'echelle d'un BGRA premultiplie vers dw x dh (WIC). */
static int scale_bgra(const unsigned char *src, int sw, int sh, unsigned char *dst, int dw, int dh)
{
    IWICBitmap *bmp = NULL;
    IWICBitmapScaler *sc = NULL;
    HRESULT hr = IWICImagingFactory_CreateBitmapFromMemory(wic, (UINT)sw, (UINT)sh,
        &GUID_WICPixelFormat32bppPBGRA, (UINT)sw * 4, (UINT)sw * sh * 4, (BYTE *)src, &bmp);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateBitmapScaler(wic, &sc);
    if (SUCCEEDED(hr)) hr = IWICBitmapScaler_Initialize(sc, (IWICBitmapSource *)bmp, (UINT)dw, (UINT)dh,
                                                        WICBitmapInterpolationModeFant);
    if (SUCCEEDED(hr)) hr = IWICBitmapScaler_CopyPixels(sc, NULL, (UINT)dw * 4, (UINT)dw * dh * 4, dst);
    if (sc) IWICBitmapScaler_Release(sc);
    if (bmp) IWICBitmap_Release(bmp);
    return SUCCEEDED(hr) ? 0 : -1;
}

/* Copie une source WIC quelconque dans un icon96, ajustee et centree. */
static int source_to_icon(IWICBitmapSource *src, icon96 *out)
{
    IWICFormatConverter *conv = NULL;
    UINT w = 0, h = 0, dw, dh;
    unsigned char *full = NULL, *reduit = NULL;
    HRESULT hr = IWICImagingFactory_CreateFormatConverter(wic, &conv);
    int rc = -1;
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_Initialize(conv, src, &GUID_WICPixelFormat32bppPBGRA,
                                                           WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_GetSize(conv, &w, &h);
    if (SUCCEEDED(hr) && w && h && w <= 8192 && h <= 8192) {
        full = (unsigned char *)malloc((size_t)w * h * 4);
        if (full && SUCCEEDED(IWICFormatConverter_CopyPixels(conv, NULL, w * 4, w * h * 4, full))) {
            dw = w >= h ? 96 : (w * 96 + h / 2) / h;
            dh = h >= w ? 96 : (h * 96 + w / 2) / w;
            if (!dw) dw = 1;
            if (!dh) dh = 1;
            reduit = (unsigned char *)malloc((size_t)dw * dh * 4);
            if (reduit && scale_bgra(full, (int)w, (int)h, reduit, (int)dw, (int)dh) == 0) {
                UINT y, ox = (96 - dw) / 2, oy = (96 - dh) / 2;
                memset(out->px, 0, sizeof out->px);
                for (y = 0; y < dh; y++)
                    memcpy(out->px + ((oy + y) * 96 + ox) * 4, reduit + (size_t)y * dw * 4, (size_t)dw * 4);
                rc = 0;
            }
        }
    }
    free(full);
    free(reduit);
    if (conv) IWICFormatConverter_Release(conv);
    return rc;
}

/* Choisit la plus grande image d'un decodeur (utile pour les .ico). */
static int decoder_to_icon(IWICBitmapDecoder *dec, icon96 *out)
{
    UINT count = 0, i, best = 0, best_area = 0;
    IWICBitmapFrameDecode *frame = NULL;
    int rc = -1;
    if (FAILED(IWICBitmapDecoder_GetFrameCount(dec, &count)) || !count) return -1;
    for (i = 0; i < count; i++) {
        UINT w = 0, h = 0;
        if (SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, i, &frame))) {
            IWICBitmapFrameDecode_GetSize(frame, &w, &h);
            if (w * h > best_area) { best_area = w * h; best = i; }
            IWICBitmapFrameDecode_Release(frame);
            frame = NULL;
        }
    }
    if (SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, best, &frame))) {
        rc = source_to_icon((IWICBitmapSource *)frame, out);
        IWICBitmapFrameDecode_Release(frame);
    }
    return rc;
}

static int is_image(const wchar_t *path)
{
    static const wchar_t *ext[] = { L".png", L".jpg", L".jpeg", L".bmp", L".gif", L".ico", L".tif", L".tiff" };
    const wchar_t *dot = wcsrchr(path, L'.');
    size_t i;
    if (!dot) return 0;
    for (i = 0; i < sizeof ext / sizeof ext[0]; i++)
        if (_wcsicmp(dot, ext[i]) == 0) return 1;
    return 0;
}

int icon_from_file(const wchar_t *path, icon96 *out)
{
    int rc = -1;
    if (!wic || GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return -1;
    if (is_image(path)) {
        IWICBitmapDecoder *dec = NULL;
        if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(wic, path, NULL, GENERIC_READ,
                                                                    WICDecodeMetadataCacheOnDemand, &dec))) {
            rc = decoder_to_icon(dec, out);
            IWICBitmapDecoder_Release(dec);
        }
    } else {
        IShellItemImageFactory *f = NULL;
        HBITMAP hbm = NULL;
        SIZE sz = { 96, 96 };
        if (SUCCEEDED(SHCreateItemFromParsingName(path, NULL, &IID_IShellItemImageFactory, (void **)&f))) {
            if (SUCCEEDED(IShellItemImageFactory_GetImage(f, sz, SIIGBF_BIGGERSIZEOK | SIIGBF_ICONONLY, &hbm))) {
                IWICBitmap *bmp = NULL;
                if (SUCCEEDED(IWICImagingFactory_CreateBitmapFromHBITMAP(wic, hbm, NULL,
                                                                         WICBitmapUsePremultipliedAlpha, &bmp))) {
                    rc = source_to_icon((IWICBitmapSource *)bmp, out);
                    IWICBitmap_Release(bmp);
                }
                DeleteObject(hbm);
            }
            IShellItemImageFactory_Release(f);
        }
    }
    return rc;
}

/* ---------- JPEG ---------- */

int render_decode(const unsigned char *data, size_t len, int *w, int *h, unsigned char **bgra)
{
    IWICStream *st = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *conv = NULL;
    UINT uw = 0, uh = 0;
    HRESULT hr;
    *bgra = NULL;
    if (!wic || !data || !len) return -1;
    hr = IWICImagingFactory_CreateStream(wic, &st);
    if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromMemory(st, (BYTE *)data, (DWORD)len);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateDecoderFromStream(wic, (IStream *)st, NULL,
                                                                       WICDecodeMetadataCacheOnDemand, &dec);
    if (SUCCEEDED(hr)) hr = IWICBitmapDecoder_GetFrame(dec, 0, &frame);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateFormatConverter(wic, &conv);
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)frame, &GUID_WICPixelFormat32bppPBGRA,
                                                           WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_GetSize(conv, &uw, &uh);
    if (SUCCEEDED(hr) && uw && uh && uw <= 8192 && uh <= 8192) {
        *bgra = (unsigned char *)malloc((size_t)uw * uh * 4);
        if (!*bgra || FAILED(IWICFormatConverter_CopyPixels(conv, NULL, uw * 4, uw * uh * 4, *bgra))) {
            free(*bgra);
            *bgra = NULL;
        }
    }
    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (st) IWICStream_Release(st);
    if (!*bgra) return -1;
    *w = (int)uw;
    *h = (int)uh;
    return 0;
}

/* Encode un BGRA (alpha ignore) en JPEG qualite 0,9, retourne a 180 degres si flip. */
static int encode_jpeg(const unsigned char *bgra, int w, int h, int flip, unsigned char **jpeg, size_t *len)
{
    IStream *st = NULL;
    IWICBitmapEncoder *enc = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    IPropertyBag2 *props = NULL;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
    unsigned char *rgb = (unsigned char *)malloc((size_t)w * h * 3);
    HGLOBAL hg = NULL;
    STATSTG stat;
    HRESULT hr;
    int i, n = w * h;
    *jpeg = NULL;
    memset(&stat, 0, sizeof stat);
    if (!rgb || !wic) { free(rgb); return -1; }
    for (i = 0; i < n; i++) {
        const unsigned char *s = bgra + (size_t)(flip ? n - 1 - i : i) * 4;
        rgb[i * 3] = s[0]; rgb[i * 3 + 1] = s[1]; rgb[i * 3 + 2] = s[2];
    }
    hr = CreateStreamOnHGlobal(NULL, TRUE, &st);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateEncoder(wic, &GUID_ContainerFormatJpeg, NULL, &enc);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Initialize(enc, st, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_CreateNewFrame(enc, &frame, &props);
    if (SUCCEEDED(hr)) {
        PROPBAG2 opt;
        VARIANT v;
        memset(&opt, 0, sizeof opt);
        opt.pstrName = L"ImageQuality";
        VariantInit(&v);
        v.vt = VT_R4;
        v.fltVal = 0.9f;
        IPropertyBag2_Write(props, 1, &opt, &v);
        hr = IWICBitmapFrameEncode_Initialize(frame, props);
    }
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_SetSize(frame, (UINT)w, (UINT)h);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_SetPixelFormat(frame, &fmt);
    if (SUCCEEDED(hr) && !IsEqualGUID(&fmt, &GUID_WICPixelFormat24bppBGR)) hr = E_FAIL;
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_WritePixels(frame, (UINT)h, (UINT)w * 3, (UINT)n * 3, rgb);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameEncode_Commit(frame);
    if (SUCCEEDED(hr)) hr = IWICBitmapEncoder_Commit(enc);
    if (SUCCEEDED(hr)) hr = IStream_Stat(st, &stat, STATFLAG_NONAME);
    if (SUCCEEDED(hr)) hr = GetHGlobalFromStream(st, &hg);
    if (SUCCEEDED(hr)) {
        size_t sz = (size_t)stat.cbSize.QuadPart;
        void *p = GlobalLock(hg);
        *jpeg = (unsigned char *)malloc(sz);
        if (p && *jpeg) { memcpy(*jpeg, p, sz); *len = sz; }
        else { free(*jpeg); *jpeg = NULL; }
        if (p) GlobalUnlock(hg);
    }
    if (props) IPropertyBag2_Release(props);
    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (enc) IWICBitmapEncoder_Release(enc);
    if (st) IStream_Release(st);
    free(rgb);
    return *jpeg ? 0 : -1;
}

/* Fond noir opaque. */
static void opaque(surface *s)
{
    int i;
    for (i = 0; i < s->w * s->h; i++) s->px[i * 4 + 3] = 255;
}

static void blend_icon(surface *s, const icon96 *icon, int size, int ox, int oy)
{
    unsigned char *reduit = (unsigned char *)malloc((size_t)size * size * 4);
    int x, y;
    if (!reduit) return;
    if (scale_bgra(icon->px, 96, 96, reduit, size, size) == 0) {
        for (y = 0; y < size; y++)
            for (x = 0; x < size; x++) {
                const unsigned char *p = reduit + ((size_t)y * size + x) * 4;
                unsigned char *d = s->px + ((size_t)(oy + y) * s->w + ox + x) * 4;
                int inv = 255 - p[3];
                d[0] = (unsigned char)(p[0] + d[0] * inv / 255);
                d[1] = (unsigned char)(p[1] + d[1] * inv / 255);
                d[2] = (unsigned char)(p[2] + d[2] * inv / 255);
            }
    }
    free(reduit);
}

#define C_TEXT RGB(0xED, 0xED, 0xEA)
#define C_RED  RGB(0xE5, 0x48, 0x4D)
#define C_BLUE RGB(0x3B, 0x6B, 0xE0)
#define C_DIM  RGB(0x55, 0x55, 0x5A)
#define C_GREY RGB(0x9A, 0x9A, 0x9E)

/* Bordure allumee et alerte par-dessus une touche 96 x 96. */
static void key_marks(surface *s, int flags)
{
    if (flags & (RK_LIT_RED | RK_LIT_BLUE)) {
        COLORREF c = flags & RK_LIT_RED ? C_RED : C_BLUE;
        fill_rect(s, 0, 0, 96, 4, c);
        fill_rect(s, 0, 92, 96, 96, c);
        fill_rect(s, 0, 4, 4, 92, c);
        fill_rect(s, 92, 4, 96, 92, c);
    }
    if (flags & RK_ALERT) {
        RECT r = { 20, 20, 76, 76 };
        disc(s, 48, 48, 28, C_RED);
        text(s, L"!", 40, FW_BOLD, RGB(255, 255, 255), r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

int render_key(const icon96 *icon, const char *title, int flags, unsigned char **jpeg, size_t *len)
{
    surface s;
    int rc = -1;
    if (surf_open(&s, 96, 96) == 0) {
        int has_title = title && *title;
        if (icon) {
            if (has_title) blend_icon(&s, icon, 56, 20, 10);
            else blend_icon(&s, icon, 72, 12, 12);
        }
        if (has_title) {
            RECT r = { 4, 72, 92, 92 };
            utext(&s, title, 13, FW_SEMIBOLD, C_TEXT, r, DT_CENTER | DT_SINGLELINE | DT_BOTTOM | DT_END_ELLIPSIS);
        }
        key_marks(&s, flags);
        opaque(&s);
        rc = encode_jpeg(s.px, 96, 96, !(flags & RK_NOFLIP), jpeg, len);
        surf_close(&s);
    }
    return rc;
}

/* ---------- consommation Claude : jauge en arc ---------- */

/* Dessin du plugin Elgato (144 px) a l'echelle 2/3, trace 3 fois plus grand puis reduit (lissage).
   Coordonnees a l'echelle 96 ; les y des textes sont des lignes de base. */
#define UK       3                       /* sur-echantillonnage */
#define UK_CX    48                      /* centre de l'arc */
#define UK_CY    44
#define UK_R     32                      /* rayon */
#define UK_W     7                       /* epaisseur du trait */
#define UK_PTS   (270 * 2 + 2)           /* un point par demi-degre */
#define UK_PI    3.14159265358979323846
#define C_TRACK  RGB(0x26, 0x26, 0x26)
#define C_LABEL  RGB(0x8E, 0x8E, 0x93)
#define C_LINE   RGB(0xF5, 0xF5, 0xF7)

static COLORREF level_color(double pct)
{
    static const COLORREF c[4] = { RGB(0x30, 0xD1, 0x58), RGB(0xFF, 0xD6, 0x0A), RGB(0xFF, 0x9F, 0x0A),
                                   RGB(0xFF, 0x45, 0x3A) };
    int l = us_level(pct);
    return c[l < 0 || l > 3 ? 0 : l];
}

/* Arc de sweep degres (0 a 270) parti de 135 degres (en bas a gauche), sens horaire a l'ecran,
   trait epais a bouts ronds. */
static void gauge_arc(surface *s, double sweep, COLORREF c)
{
    POINT pt[UK_PTS];
    LOGBRUSH lb;
    HPEN pen, old;
    int i, n;
    if (!(sweep > 0)) return;
    if (sweep > 270) sweep = 270;
    n = (int)(sweep * 2) + 2;
    if (n > UK_PTS) n = UK_PTS;
    for (i = 0; i < n; i++) {
        double a = (135.0 + sweep * i / (n - 1)) * UK_PI / 180.0;
        pt[i].x = (LONG)floor(UK * (UK_CX + UK_R * cos(a)));
        pt[i].y = (LONG)floor(UK * (UK_CY + UK_R * sin(a)));
    }
    memset(&lb, 0, sizeof lb);
    lb.lbStyle = BS_SOLID;
    lb.lbColor = c;
    pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, UK * UK_W, &lb, 0, NULL);
    if (!pen) return;
    old = (HPEN)SelectObject(s->dc, pen);
    Polyline(s->dc, pt, n);
    GdiFlush();
    SelectObject(s->dc, old);
    DeleteObject(pen);
}

static HFONT ui_font(int px, int weight)
{
    return CreateFontW(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

/* Texte pose sur la ligne de base y, centre sur cx ; t2 (facultatif) le suit en taille px2.
   extra : espace ajoute entre les lettres. */
static void base_text(surface *s, int cx, int y, const wchar_t *t, int px, const wchar_t *t2, int px2,
                      int weight, int extra, COLORREF c)
{
    HFONT f1, f2 = NULL, old;
    SIZE a = { 0, 0 }, b = { 0, 0 };
    int n1, n2 = 0, x;
    if (!t || !*t) return;
    n1 = (int)wcslen(t);
    f1 = ui_font(px, weight);
    old = (HFONT)SelectObject(s->dc, f1);
    GdiFlush();
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, c);
    SetTextAlign(s->dc, TA_BASELINE | TA_LEFT | TA_NOUPDATECP);
    SetTextCharacterExtra(s->dc, extra);
    GetTextExtentPoint32W(s->dc, t, n1, &a);
    if (t2 && *t2) {
        n2 = (int)wcslen(t2);
        f2 = ui_font(px2, weight);
        SelectObject(s->dc, f2);
        GetTextExtentPoint32W(s->dc, t2, n2, &b);
    }
    x = cx - (a.cx + b.cx - extra) / 2;   /* l'espace apres la derniere lettre ne compte pas */
    SelectObject(s->dc, f1);
    TextOutW(s->dc, x, y, t, n1);
    if (f2) {
        SelectObject(s->dc, f2);
        TextOutW(s->dc, x + a.cx, y, t2, n2);
    }
    GdiFlush();
    SetTextCharacterExtra(s->dc, 0);
    SetTextAlign(s->dc, TA_TOP | TA_LEFT | TA_NOUPDATECP);
    SelectObject(s->dc, old);
    DeleteObject(f1);
    if (f2) DeleteObject(f2);
}

/* Jauge (has_pct) ou tiret, libelle, puis une ou deux lignes en bas. */
static int usage_key(double pct, int has_pct, const char *label, const char *l1, const char *l2,
                     int flags, unsigned char **jpeg, size_t *len)
{
    surface big, s;
    int rc = -1;
    *jpeg = NULL;
    if (!wic) return -1;
    if (!(pct >= 0)) pct = 0;   /* NaN aussi */
    if (pct > 100) pct = 100;
    memset(&s, 0, sizeof s);
    if (surf_open(&big, 96 * UK, 96 * UK) == 0) {
        wchar_t *wl = u8_to_w(label), *w1 = u8_to_w(l1), *w2 = u8_to_w(l2);
        int cx = UK * UK_CX;
        gauge_arc(&big, 270, C_TRACK);
        if (has_pct) {
            COLORREF c = level_color(pct);
            wchar_t num[8];
            swprintf(num, 8, L"%d", (int)floor(pct + 0.5));
            gauge_arc(&big, 270 * pct / 100, c);
            base_text(&big, cx, UK * 53, num, UK * 24, L"%", UK * 11, FW_SEMIBOLD, 0, c);
        } else {
            base_text(&big, cx, UK * 53, L"\x2013", UK * 20, NULL, 0, FW_SEMIBOLD, 0, C_LABEL);
        }
        base_text(&big, cx, UK * 73, wl, UK * 9, NULL, 0, FW_SEMIBOLD, UK, C_LABEL);
        if (w1 && *w1 && w2 && *w2) {
            base_text(&big, cx, UK * 84, w1, UK * 9, NULL, 0, FW_NORMAL, 0, C_LINE);
            base_text(&big, cx, UK * 94, w2, UK * 9, NULL, 0, FW_NORMAL, 0, C_LINE);
        } else {
            base_text(&big, cx, UK * 90, w1 && *w1 ? w1 : w2, UK * 11, NULL, 0, FW_NORMAL, 0, C_LINE);
        }
        free(wl);
        free(w1);
        free(w2);
        GdiFlush();
        opaque(&big);
        if (surf_open(&s, 96, 96) == 0 && scale_bgra(big.px, big.w, big.h, s.px, 96, 96) == 0) {
            key_marks(&s, flags);
            opaque(&s);
            rc = encode_jpeg(s.px, 96, 96, !(flags & RK_NOFLIP), jpeg, len);
        }
        surf_close(&s);
    }
    surf_close(&big);
    return rc;
}

int render_usage(double pct, const char *label, const char *reset, int flags, unsigned char **jpeg, size_t *len)
{
    return usage_key(pct, 1, label, reset, NULL, flags, jpeg, len);
}

int render_usage_msg(const char *label, const char *line1, const char *line2, int flags,
                     unsigned char **jpeg, size_t *len)
{
    return usage_key(0, 0, label, line1, line2, flags, jpeg, len);
}

/* Texte d'un element de l'Infobar : x selon l'alignement, centre vertical sur y (cellule ascent + descent).
   maxw > 0 : largeur au-dela de laquelle le texte finit par des points de suspension. */
static void bar_text(surface *s, const wchar_t *t, const bar_item *it, int weight, COLORREF c, int maxw)
{
    wchar_t *face = u8_to_w(it->font);
    HFONT f = CreateFontW(-it->size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, face ? face : L"Segoe UI");
    HFONT old = (HFONT)SelectObject(s->dc, f);
    TEXTMETRICW tm;
    SIZE sz = { 0, 0 };
    int len = (int)wcslen(t), left;
    GdiFlush();
    GetTextMetricsW(s->dc, &tm);
    GetTextExtentPoint32W(s->dc, t, len, &sz);
    left = it->align == ALIGN_CENTER ? it->x - sz.cx / 2 : it->align == ALIGN_RIGHT ? it->x - sz.cx : it->x;
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, c);
    if (maxw > 0 && sz.cx > maxw) {
        RECT r;
        r.left = it->x;
        r.top = it->y - (tm.tmAscent + tm.tmDescent) / 2;
        r.right = it->x + maxw;
        r.bottom = r.top + tm.tmAscent + tm.tmDescent;
        DrawTextW(s->dc, t, len, &r, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    } else {
        TextOutW(s->dc, left, it->y - (tm.tmAscent + tm.tmDescent) / 2, t, len);
    }
    GdiFlush();
    SelectObject(s->dc, old);
    DeleteObject(f);
    free(face);
}

int render_bar_page(const char *name, int page, int count, const bar_item *name_it, const bar_item *dots_it,
                    int flags, unsigned char **jpeg, size_t *len)
{
    surface s;
    int rc = -1, i, maxw = 0;
    double d = dots_it->size, total = (2 * count - 1) * d;
    double left = dots_it->align == ALIGN_CENTER ? dots_it->x - total / 2
                : dots_it->align == ALIGN_RIGHT ? dots_it->x - total : dots_it->x;
    /* nom aligne a gauche avec les points a sa droite, sur la meme bande : il s'arrete 12 px avant eux */
    if (count > 1 && name_it->align == ALIGN_LEFT && left > name_it->x
        && abs(name_it->y - dots_it->y) <= (name_it->size + dots_it->size) / 2)
        maxw = (int)left - 12 - name_it->x;
    if (surf_open(&s, BAR_W, BAR_H) == 0) {
        wchar_t *w = u8_to_w(name);
        if (w) {
            bar_text(&s, w, name_it, FW_SEMIBOLD, C_TEXT, maxw > 0 ? maxw : 0);
            free(w);
        }
        if (count > 1) {   /* points : un diametre d'ecart, ancres comme un texte */
            for (i = 0; i < count; i++)
                disc(&s, left + i * 2 * d + d / 2, dots_it->y, d / 2, i == page ? C_TEXT : C_DIM);
        }
        opaque(&s);
        rc = encode_jpeg(s.px, BAR_W, BAR_H, !(flags & RK_NOFLIP), jpeg, len);
        surf_close(&s);
    }
    return rc;
}

int render_bar_clock(const SYSTEMTIME *t, const bar_item *time_it, const bar_item *date_it,
                     int flags, unsigned char **jpeg, size_t *len)
{
    surface s;
    int rc = -1;
    wchar_t hm[8], date[64];
    swprintf(hm, 8, L"%02d:%02d", (int)t->wHour, (int)t->wMinute);
    if (!GetDateFormatEx(L"fr-FR", 0, t, L"dddd dd/MM", date, 64, NULL)) date[0] = 0;
    if (surf_open(&s, BAR_W, BAR_H) == 0) {
        bar_text(&s, hm, time_it, FW_SEMIBOLD, C_TEXT, 0);
        bar_text(&s, date, date_it, FW_NORMAL, C_GREY, 0);
        opaque(&s);
        rc = encode_jpeg(s.px, BAR_W, BAR_H, !(flags & RK_NOFLIP), jpeg, len);
        surf_close(&s);
    }
    return rc;
}

/* ---------- icones en base64 ---------- */

int icon_to_b64(const icon96 *in, char **b64)
{
    surface s;
    unsigned char *j = NULL;
    size_t n = 0, cap;
    int rc = -1;
    *b64 = NULL;
    if (surf_open(&s, 96, 96) != 0) return -1;
    blend_icon(&s, in, 96, 0, 0);
    opaque(&s);
    if (encode_jpeg(s.px, 96, 96, 0, &j, &n) == 0) {
        cap = (n + 2) / 3 * 4 + 1;
        *b64 = (char *)malloc(cap);
        if (*b64 && b64_encode(j, n, *b64, cap)) rc = 0;
        else { free(*b64); *b64 = NULL; }
    }
    free(j);
    surf_close(&s);
    return rc;
}

int icon_from_b64(const char *b64, icon96 *out)
{
    size_t n = strlen(b64), got = 0;
    unsigned char *raw = (unsigned char *)malloc(n + 1), *px = NULL;
    int w = 0, h = 0, rc = -1;
    if (!raw) return -1;
    if (b64_decode(b64, raw, n + 1, &got) == 0 && render_decode(raw, got, &w, &h, &px) == 0) {
        if (w == 96 && h == 96) { memcpy(out->px, px, sizeof out->px); rc = 0; }
        free(px);
    }
    free(raw);
    return rc;
}
