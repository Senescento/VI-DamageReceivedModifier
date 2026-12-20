// ViceHook SDK: the functions ViceHook.dll exports to plugins (.asi).
//
// The shape follows Script Hook V's SDK on purpose: register a script, loop
// with WAIT, call natives by their 64-bit id. Link against ViceHook.lib.
// This file and types.h are plain C11 too, for bindings (Rust's bindgen, Zig, C#): natives.h and nativecaller.h are
// C++ only.
#pragma once
#include <windows.h>
#include "types.h"

#ifdef __cplusplus
#define VH_EXTERN extern "C"
#else
#define VH_EXTERN extern
#endif
#ifdef VICEHOOK_BUILDING
#define VH_API VH_EXTERN __declspec(dllexport)
#else
#define VH_API VH_EXTERN __declspec(dllimport)
#endif
// A retired export: VH_API VH_DEPRECATED("use X") ... It keeps working for at least 12 months after (STABILITY.md),
// and the compiler warns a plugin that still calls it. Since ViceHook 0.12.0.
#define VH_DEPRECATED(why) __declspec(deprecated(why))

// ---- Scripts --------------------------------------------------------------
// A script's main function runs as a fiber on the game's script update
// thread. It must loop forever and call scriptWait() every iteration.
// scriptRegister and scriptUnregister: any thread, DllMain included.
VH_API void scriptRegister(HMODULE module, void (*main)());
VH_API void scriptUnregister(HMODULE module);
// Another script for the same module, in a fiber of its own beside the first, as in Script Hook V: the same as calling
// scriptRegister again. scriptUnregister ends them all. A null main is ignored (by scriptRegister too). Any thread,
// DllMain included. Since ViceHook 0.11.0 (GetProcAddress for older ones).
VH_API void scriptRegisterAdditionalThread(HMODULE module, void (*main)());
// Gives the frame back to the game; resumes after at least `ms` milliseconds
// (0 = next frame). Only valid inside a script's main fiber.
VH_API void scriptWait(DWORD ms);
#define WAIT(ms) scriptWait(ms)

// ---- Natives --------------------------------------------------------------
// Natives are called by their 64-bit id (see natives.h). Only from a script
// fiber. nativeCall returns the result cells (up to 16).
VH_API void nativeInit(uint64_t id);
VH_API void nativePush64(uint64_t cell);
VH_API uint64_t* nativeCall();
// TRUE when the id was found in the running game. Any thread, once ViceHook has started (not from DllMain).
VH_API BOOL nativeExists(uint64_t id);

// ---- Keyboard and pad -----------------------------------------------------
// Called on the script thread for each key transition while the game window
// has focus. Same signature as Script Hook V's KeyboardHandler. Pad buttons
// also arrive while the game is in plain view behind another program (gameInView). Pad buttons
// (see getPadState: XInput, and SDL 3 under larp) arrive here too, as VK_GAMEPAD_A ... VK_GAMEPAD_VIEW
// (winuser.h): A B X Y, the shoulders, the triggers, the d-pad, Menu and View.
// No keys reach plugins while ViceHook's console is open. Register and unregister from any thread; a handler
// unregistered off the script thread may still get that frame's keys.
typedef void (*KeyboardHandler)(DWORD key, WORD repeats, BYTE scanCode, BOOL isExtended,
                                BOOL isWithAlt, BOOL wasDownBefore, BOOL isUpNow);
VH_API void keyboardHandlerRegister(KeyboardHandler handler);
VH_API void keyboardHandlerUnregister(KeyboardHandler handler);
// Keeps input from the game for this frame: call it every frame you need it
// (it lapses on its own). The game reads the keyboard through the layer, which
// is blocked for every key; for pads only the d-pad, A and B are blocked: Xbox
// pads read through XInput, and under larp every pad it reads through SDL 3.
// blockGameInput and blockGameKey: any thread (the block is for the frame being built).
#define VH_BLOCK_KEYBOARD 1
#define VH_BLOCK_PAD_NAV 2
// VH_BLOCK_MOUSE (since ViceHook 0.12.0): mouse clicks and wheel turns over the game's window. A release whose press
// the game got still reaches it. getMouseState still sees them.
#define VH_BLOCK_MOUSE 4
// VH_BLOCK_MOUSE_POINTER (since ViceHook 1.0.0): VH_BLOCK_MOUSE, and while a layer holds the cursor for its camera
// (GetClipCursor gives a box of a few pixels at most: larp's keyboard-and-mouse mode hides the cursor and pins it to the
// window's centre) mouse moves are kept from the game too, and getMouseState's x and y follow the mouse from the
// window's centre: draw a pointer of your own there. Without such a layer it is VH_BLOCK_MOUSE.
#define VH_BLOCK_MOUSE_POINTER 8
VH_API void blockGameInput(uint32_t what);
// Keeps one key (a virtual-key code) from the game for this frame; call it every frame, per key, as above. Other keys
// still reach the game. Since ViceHook 0.9.0 (ViceMenu keeps its own keys from the game with it).
VH_API void blockGameKey(int vk);
// The text a press of key VK (a virtual-key code, as a KeyboardHandler gets it) types with the Shift, Ctrl and Alt keys
// held now, AltGr included, in the calling thread's keyboard layout: what ViceHook's console inserts. UTF-8 into OUT,
// cut to CAP bytes at a whole character; returns the whole length, 0 for a key that types nothing (F1, the arrows,
// Enter, Backspace, Ctrl+C, a dead key, a pad button) and for a VK above 255. Caps Lock is not read, and dead keys don't combine. Any thread. Since ViceHook 0.10.0
// (GetProcAddress for older ones).
VH_API int keyToText(DWORD vk, char* out, int cap);
// Every pad ViceHook reads, merged: XInput pads (Xbox pads, and anything
// DS4Windows or Steam shows as one) and, under a layer that reads controllers
// through SDL 3 (larp), the pads it sees, PlayStation pads included. Same layout
// as XINPUT_GAMEPAD: XINPUT_GAMEPAD_* button bits (A is cross, B circle), sticks
// -32768..32767 with up and right positive, triggers 0..255. Never blocked.
// FALSE, all zero, without a pad. Script thread only (from a script fiber or a
// keyboard handler): the merged state is kept without a lock; off it FALSE, all zero. Since ViceHook
// 0.6.0: a plugin that should also run under older builds looks it up with
// GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "getPadState").
typedef struct VhPad {
    WORD buttons;
    BYTE leftTrigger, rightTrigger;
    SHORT thumbLX, thumbLY, thumbRX, thumbRY;
} VhPad;
VH_STATIC_ASSERT(sizeof(VhPad) == 12, "VhPad keeps its size for good");
VH_API BOOL getPadState(VhPad* out);
// The kind of pad used last, for button prompts: VH_PAD_XBOX (any XInput pad), VH_PAD_PLAYSTATION (one the layer reads
// through SDL 3 as a PlayStation 3, 4 or 5 pad), VH_PAD_OTHER (another SDL pad), 0 before any pad was seen. Script
// thread only, as getPadState. Since ViceHook 0.12.0 (GetProcAddress for older ones).
#define VH_PAD_XBOX 1
#define VH_PAD_PLAYSTATION 2
#define VH_PAD_OTHER 3
VH_API int getPadKind();
// The mouse over the game's window: x and y from 0 to 1 of its client area (outside it they go past), inside, the
// buttons held (bit 0 left, 1 right, 2 middle) and wheel, a running total in WHEEL_DELTA units (120 a notch: compare
// with the last call). The buttons and the wheel count clicks kept from the game by VH_BLOCK_MOUSE too. Set size to
// sizeof(VhMouse) first. FALSE, with x, y and inside 0, while the game's window is not in front. Any thread. Since
// ViceHook 0.12.0 (GetProcAddress for older ones).
typedef struct VhMouse {
    uint32_t size;
    float x, y;
    BOOL inside;
    uint32_t buttons;
    int32_t wheel;
} VhMouse;
VH_STATIC_ASSERT(sizeof(VhMouse) == 24, "VhMouse keeps its size for good");
VH_API BOOL getMouseState(VhMouse* out);

// ---- Overlay drawing ------------------------------------------------------
// GTA VI has no script drawing natives, so ViceHook draws a 2D overlay on top
// of the game window. Coordinates are 0..1 of the window, origin top left.
// Draw every frame you want it shown; the list is cleared each frame.
// The drawing calls take any thread: from another one, the item lands in the frame being built.
// rgba = 0xRRGGBBAA (alpha 0 = skip, anything else is drawn).
VH_API void drawRect(float x, float y, float w, float h, uint32_t rgba);
// size: text height as a fraction of window height. align: 0 left, 1 centre, 2 right.
VH_API void drawText(const char* utf8, float x, float y, float size, uint32_t rgba, int align);
// How wide drawText draws that text at that size, as a fraction of the window's width (x units), trailing spaces
// included: measured with the font and the text path the overlay uses here (DirectWrite, or GDI where it draws in
// software). 0 for an empty text, and until ViceHook has found the game window (a moment after it starts). The
// answer changes with the window's size (pixels are rounded, and text is never under 6 pixels high): measure again
// after a resize rather than keeping it. Any thread. Since ViceHook 0.10.0 (GetProcAddress for older ones).
VH_API float getTextWidth(const char* utf8, float size);
// Any thread. PNG, JPEG, BMP, GIF and TIFF paths are relative to ViceHook's
// folder unless absolute. Load once and draw every frame.
// Returns a nonnegative texture id for drawImage (0 is valid), or -1 on failure.
// Keep only ids >= 0. A registered path keeps its id. At most 64 images stay decoded.
//
// New in ViceHook 0.12.0: game-preview:v/<key> requests a
// vehicle picture and game-preview:i/<key> an icon on a dark background.
// <key> is the nonzero UI texture name64 as 16 lowercase hex digits without 0x.
// For these requests only, -2 means the store is opening. Retry on a later frame,
// never spin or pass a negative id to drawImage. -1 means unavailable.
// ViceHook 0.11.0 and earlier only accept file paths.
// Newer than ViceHook 0.15.0: game-picture:<name> loads any picture of the game's UI store as it is (its own size
// and alpha) by the texture's name, game-picture:#<key> by its name64 key; the same -2 and -1 apply.
VH_API int createTexture(const char* utf8Path);
// h <= 0 keeps the image's aspect ratio. opacity 0..1. Newer than ViceHook 0.14.2: a GIF of several frames plays, as
// browsers play it, and drawImageAdd plays it too (getImageInfo, drawImageFrame below).
VH_API void drawImage(int texture, float x, float y, float w, float h, float opacity);
// A picture from memory, no file: premultiplied BGRA pixels (0xAARRGGBB as a uint32), width * height of them, row
// after row. Copied; drawn with drawImage like a file's. setTexturePixels gives such a texture new pixels (any size),
// drawn from the next frame on (FALSE for an id that createTextureFromPixels didn't make). -1 for no pixels, a
// width or height of 0 or below, or over 8192. Each call makes a new texture: make one and give it new pixels with
// setTexturePixels. Any thread. Newer than ViceHook 0.14.2 (GetProcAddress for older ones).
VH_API int createTextureFromPixels(const uint32_t* bgra, int width, int height);
VH_API BOOL setTexturePixels(int texture, const uint32_t* bgra, int width, int height);
// A message in the corner of the screen for a few seconds; up to five stack.
// Any thread.
VH_API void showNotification(const char* utf8);
// The eight below: since ViceHook 0.11.0 (GetProcAddress for older ones). The drawing calls take any thread, as drawRect;
// preloadTextures and releaseTexture too. A call with a NaN, an infinity or a
// number past 1e6 either way in any coordinate or size draws nothing.
// drawText in another font: 0 Segoe UI SemiBold (drawText's), 1 Impact, 2 Bahnschrift Bold Condensed, 3 Bahnschrift
// SemiBold SemiCondensed, 4 Bahnschrift Light, 5 Georgia; newer than 0.14.2, also a number from createFont; any other
// number is 0. A font Windows lacks falls back to another. Where the overlay draws in software (Wine), the fonts are
// GDI's and may not be these. getTextWidth measures font 0 only (getTextWidthFont, newer than 0.14.2, any of them).
VH_API void drawTextFont(const char* utf8, float x, float y, float size, uint32_t rgba, int align, int font);
// A filled polygon of n points (3 to 64), xy as x,y pairs in 0..1 of the window. A shape that crosses itself fills
// even-odd. The points are copied.
VH_API void drawPoly(const float* xy, int n, uint32_t rgba);
// A straight line with flat ends. width is a fraction of the window's height. A line is never thinner than half a
// pixel, or one pixel where the overlay draws in software (Wine), so 0 draws the thinnest line.
VH_API void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba);
// What is drawn from beginMask to its endMask shows only where the grid lets it through: w x h bytes (1 to 512 each),
// rows from the top, 0 hidden and 255 shown, stretched smoothly over the whole window. Masks nest; one left open ends
// with the frame's list, and an endMask without a beginMask does nothing. A beginMask refused (a null grid, a size out
// of range) masks nothing, but still pairs with its endMask. The grid is copied; a grid that changes repaints the
// whole overlay, so change it seldom.
VH_API void beginMask(const uint8_t* alpha, int w, int h);
VH_API void endMask();
// Adds an image's light to what is drawn under it (black adds nothing): each colour channel gets the image's times
// tint's (0xRRGGBBSS) times SS/128 (128 adds the image as it is, 255 about twice), capped at 255; alpha becomes at
// least the brightest channel, so light on nothing shows as opaque colour. The image is stretched over x, y, w, h;
// w and h must be over 0. Drawn on the CPU, and not inside a mask (it draws nothing there). With Direct2D, each run
// of these calls in a row copies the repainted part of the window out and back once, so draw glows one after another.
VH_API void drawImageAdd(int texture, float x, float y, float w, float h, uint32_t tint);
// Decodes these textures (ids from createTexture) on a worker thread now, so the first frame that draws them doesn't
// wait for it. Ids already decoded, being decoded, or not valid are skipped, and at most 64 wait at a time (the rest
// decode when drawn). Preloaded images count against the 64 kept decoded: preload what you draw soon. The ids are
// copied.
VH_API void preloadTextures(const int* ids, int n);
// Frees a texture's decoded image. The id stays valid: drawn again, it is decoded again. createTexture gives one path
// one id, so a texture created twice from the same path is released for both. An unknown id is ignored.
VH_API void releaseTexture(int texture);
// The four below: newer than ViceHook 0.14.2 (GetProcAddress for older ones). Any thread.
// A font for drawTextFont and getTextWidthFont: a font file (.ttf, .otf, .ttc; relative to ViceHook's folder unless
// absolute), or a family installed in Windows by its name ("Arial Black"). WEIGHT 1 to 999 (100 thin, 400 regular, 700
// bold, 900 black; 0: a file's own, else 400) and ITALIC choose a face of the family; one the font lacks is made from
// the nearest (bolder or slanted). Returns its font number (64 and up), the same one again for the same file or family,
// weight and italic; or -1: no such file or family, not a TrueType or OpenType font, or 64 fonts made already
// (ViceHook.log says which). A file's font is this process's alone; nothing is installed. Where the overlay draws in
// software (Wine) the text is GDI's, as for the other fonts.
VH_API int createFont(const char* utf8PathOrFamily, int weight, BOOL italic);
// getTextWidth in drawTextFont's font FONT (0 to 5, or a number from createFont; any other draws and measures as 0).
VH_API float getTextWidthFont(const char* utf8, float size, int font);
// A picture's size in pixels, its frames (1 for a still picture) and how long one play of them takes in ms (0 for a
// still picture); any pointer may be NULL. Reads the file's header if it isn't decoded yet. FALSE for an id that
// isn't a texture, a file that can't be read, or a game picture not drawn yet. A GIF's frames last as browsers show
// them (a delay under 20 ms is 100 ms). It plays from the first time it is drawn after it is decoded, as many times as
// the file says (most GIFs: forever), then stays on its last frame. At most 64 MB of its frames are kept: a longer or
// bigger one plays the frames that fit, and getImageInfo counts only those.
VH_API BOOL getImageInfo(int texture, int* width, int* height, int* frames, int* durationMs);
// drawImage of frame FRAME (0 is the first; past the last it counts round again) of an animated GIF, for a plugin that
// plays it on its own clock (restarts it, pauses it, plays it backwards, ties it to a value). Any other picture: as
// drawImage. A negative FRAME draws nothing.
VH_API void drawImageFrame(int texture, int frame, float x, float y, float w, float h, float opacity);
// Newer than ViceHook 0.18.0 (GetProcAddress for older ones). Any thread.
// Part of a picture: the rectangle SX, SY, SW, SH of the texture, in its pixels (from its top left), drawn into x, y,
// w, h as drawImage draws a whole one (h <= 0 keeps the part's aspect ratio). Nothing for a part of no size.
VH_API void drawImagePart(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float opacity);
// The game's font glyphs and button icons as one picture with their places. The glyphs and icons are drawn from the
// outlines in the player's own game files (gfxfontlib_efigs.gfx: 17 fonts; input_icons.gfx: 38 buttons named
// Main_Button_<n>), which vicerpf copies out, so it needs vicerpf.exe and the game's folder as rpfModInstall does.
// gameAtlas: 1 ready (the texture, the picture's size and the glyphs' size in pixels to the em), 0 being made (the
// first call starts it, a few seconds; ask again on a later frame), -1 failed (gameAtlasError says why, and returns
// the length of that text). The glyphs are white: draw them with drawImagePart. A place is in the picture's pixels;
// for a glyph, originX and originY are where its pen point (on the baseline) is inside the place and advance is how
// far the pen moves on, all at the atlas' size: scale them with the size you draw at.
typedef struct VhAtlasPlace { int x, y, w, h; float originX, originY, advance; } VhAtlasPlace;
VH_API int gameAtlas(int* texture, int* width, int* height, float* em);
VH_API int gameAtlasError(char* out, int cap);
// The fonts by index from 0 (FALSE past the last): name ("pricedown", "futura_book", ...), ascent and descent.
VH_API BOOL gameAtlasFont(int index, char* name, int cap, float* ascent, float* descent);
// A glyph by its font's name (case ignored) and character code; FALSE when the font lacks it.
VH_API BOOL gameAtlasGlyph(const char* font, uint32_t code, VhAtlasPlace* out);
// A button icon by name ("Main_Button_23"); the names by index from 0 with gameAtlasIconName (FALSE past the last).
VH_API BOOL gameAtlasIcon(const char* name, VhAtlasPlace* out);
VH_API BOOL gameAtlasIconName(int index, char* name, int cap);
// Newer than ViceHook 0.19.0 (GetProcAddress for older ones). Any thread. Atlases of other sizes, for text that has to
// stay sharp large: gameAtlasAt is one at EM pixels to the em (8 to 512) of every font and the icons (FONT null or
// "", the icons at EM/32 times their size), or of one font alone (FONT by name, case ignored; no icons), so a display
// font can be big without a picture of all 17 (pricedown alone at 180 px is about 2000 x 1000). The same states as
// gameAtlas, each atlas made once when it is first asked for and kept; gameAtlasAtError says why one failed (-1 for
// an EM out of range). Its places are in its own picture, at its size: gameAtlasAtGlyph names the atlas as gameAtlasAt
// does (ATLASFONT and EM), then the glyph's FONT and CODE; gameAtlasAtIcon takes the EM of an every-font atlas.
VH_API int gameAtlasAt(const char* font, float em, int* texture, int* width, int* height);
VH_API int gameAtlasAtError(const char* font, float em, char* out, int cap);
VH_API BOOL gameAtlasAtGlyph(const char* atlasFont, float em, const char* font, uint32_t code, VhAtlasPlace* out);
VH_API BOOL gameAtlasAtIcon(float em, const char* name, VhAtlasPlace* out);
// Newer than ViceHook 0.19.0. The game's fonts as one signed distance field picture, sharp at any size drawn with
// drawImagePartSdf (W17): gameAtlasSdf is every font at 32 px to the em with a 4 px reach (FONT null or "") or one
// font alone at 48 with 6, no icons; the same states as gameAtlas, SPREAD the reach for drawImagePartSdf.
// gameAtlasSdfGlyph names the atlas (ATLASFONT) and then the glyph (FONT, CODE); its place includes the reach on every
// side, and its pen point and advance are at the atlas' size, as the other atlases' are. Any thread.
VH_API int gameAtlasSdf(const char* font, int* texture, int* width, int* height, float* em, float* spread);
VH_API int gameAtlasSdfError(const char* font, char* out, int cap);
VH_API BOOL gameAtlasSdfGlyph(const char* atlasFont, const char* font, uint32_t code, VhAtlasPlace* out);
// Part of a distance field picture drawn sharp at x, y, w, h (w and h over 0), in RGBA (0xRRGGBBAA): SPREAD is the
// field's reach in the picture's pixels (gameAtlasSdf's). The overlay makes the part at that size once and keeps it, so
// drawing the same text at the same size each frame costs no more than drawImage. Any thread. Newer than 0.19.0.
VH_API void drawImagePartSdf(int texture, float sx, float sy, float sw, float sh, float x, float y, float w, float h, uint32_t rgba, float spread);
// Styled text (B28): a style made once and used for any number of texts. TEXTSIZE is drawText's size; RGBA the fill,
// the top colour when RGBABOTTOM (the bottom colour of a gradient from the text's highest ink to its lowest) isn't 0.
// OUTLINE is the outline's width (a fraction of the window's height, as TEXTSIZE; drawn up to 16 pixels) in
// OUTLINERGBA. A shadow in SHADOWRGBA (0: none) sits SHADOWX, SHADOWY away (fractions of the window's height), softened
// by SHADOWBLUR (the same; up to 32 pixels); it takes the outline's shape when there is one. TRACKING is extra space
// after each letter as a fraction of the text's size (below 0 tightens it); NOKERNING 1 turns the font's kerning off
// (the game's fonts have none). ALIGN: 0 left, 1 centre, 2 right. FIT says what happens in a box: VH_TEXT_ONE_LINE
// keeps each line whole, VH_TEXT_WRAP breaks lines at the box's width, VH_TEXT_SHRINK wraps and then makes the text
// smaller until it fits the box's height too (down to 6 pixels). LINESPACING is the line height as a multiple of the
// font's (0: 1). FONT is drawTextFont's font, for drawTextStyled.
#define VH_TEXT_ONE_LINE 0
#define VH_TEXT_WRAP 1
#define VH_TEXT_SHRINK 2
typedef struct VhTextStyle {
    uint32_t size;  // sizeof(VhTextStyle)
    int font;
    float textSize;
    uint32_t rgba, rgbaBottom;
    float outline;
    uint32_t outlineRgba;
    float shadowX, shadowY, shadowBlur;
    uint32_t shadowRgba;
    float tracking;
    int noKerning, align, fit;
    float lineSpacing;
} VhTextStyle;
VH_STATIC_ASSERT(sizeof(VhTextStyle) == 64, "VhTextStyle grows only at its end");
// A style's number for drawTextStyled and drawGameText (0 and up), the same one for a style with the same values; -1
// for a null STYLE, a SIZE under 8, or 256 styles made already. A SIZE short of sizeof(VhTextStyle) reads the fields it
// covers, the rest as 0.
VH_API int textStyleCreate(const VhTextStyle* style);
// UTF-8 text in style STYLE, in the box X, Y, W, H (fractions of the window): it starts at the box's top and is aligned
// in its width. W 0 or less: no box, so X is where the text starts, its middle or its end, as drawText's align, and no
// line breaks but the text's own. H 0 or less: no limit on its height. The text with its style is made into a picture
// once, on the calling thread, and kept while it is drawn: the same text costs drawImage's time after the first frame,
// but text that changes every frame is made again every frame (drawText is cheaper for that). Nothing for an unknown
// STYLE. Any thread. Newer than 0.20.0.
VH_API void drawTextStyled(const char* utf8, float x, float y, float w, float h, int style);
// drawTextStyled in one of the game's own fonts, by its name ("pricedown", as gameAtlasFont names them), drawn from
// gameAtlasSdf(FONT): nothing until that atlas is ready (the first call starts it; draw it again each frame) or when it
// failed. A character the font lacks is a gap. Any thread. Newer than 0.20.0.
VH_API void drawGameText(const char* font, const char* utf8, float x, float y, float w, float h, int style);
// Cached layers (B29): a group of drawing calls kept and drawn again with one call, for a panel that changes seldom.
// layerBegin(0) makes a layer and returns its number (1 and up; -1 past 1024 layers, or while this thread records one
// already); layerBegin(LAYER) records that layer again. Until layerEnd, this thread's drawing calls (any of the overlay's,
// drawTextStyled and other layers' layerDraw too) go into the layer instead of the frame; record it between two waits
// (a script that waits first ends its recording there, as if it called layerEnd). layerDraw adds the layer to
// this frame, moved DX, DY (fractions of the window; a mask's grid doesn't move), as often as you like: one call in
// place of all of its own. Recording the same calls again changes nothing; a layer whose calls changed is painted again
// once. A layer keeps at most 65536 calls. layerFree lets a layer go (its number may be given out again); layerDraw of
// a layer freed or never made draws nothing. Any thread. Newer than 0.20.0.
VH_API int layerBegin(int layer);
VH_API void layerEnd();
VH_API void layerDraw(int layer, float dx, float dy);
VH_API void layerFree(int layer);
// The game's picture blurred behind a panel: the rectangle X, Y, W, H (W and H over 0), STRENGTH as a fraction of the
// window's height (about how far a pixel spreads; 0 to 1, up to 250 pixels), then TINT (0xRRGGBBAA, alpha 0 for none)
// over it as drawRect draws it. Draw the panel after it, every frame. Only the game's own picture is blurred, not what
// the overlay draws. The blur needs the overlay drawn in the game's frame (ViceHook.ini [overlay] in_frame=1); in the
// overlay's own window only the tint shows. Any thread. Newer than 0.20.0.
VH_API void drawBlur(float x, float y, float w, float h, float strength, uint32_t tint);
// A rectangle filled with a fade from FROM to TO (0xRRGGBBAA each), top to bottom, or left to right when ACROSS is not
// 0. RADIUS rounds its corners and LINE, when over 0, draws only its outline that wide, inside the rectangle (both
// fractions of the window's height). W and H must be over 0. clipBegin keeps what is drawn after it inside the
// rectangle X, Y, W, H until its clipEnd, for a list that scrolls inside a panel. Clips nest and work with masks; a
// clipEnd closes the innermost clip still open (and a mask opened inside it), one left open ends with the frame's
// list, and a clipEnd without a clipBegin does nothing. Inside a layer a clip moves with layerDraw's offset.
// drawImageAdd draws nothing inside a clip. A reusable canvas is a layer: record it once with layerBegin and
// layerEnd, then layerDraw it each frame. Any thread. Newer than 0.23.0.
VH_API void drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius,
                         float line);
VH_API void clipBegin(float x, float y, float w, float h);
VH_API void clipEnd();
// The game's catalogues as JSON (W18): KIND is "weapon", "vehicle", "ped", "clothing", "kit", "part", "paint" or
// "shopitem". The answer is one JSON array of objects {"kind","key","id","label","name"} ("slot" too for part and paint):
// KEY stays the same across runs, lower-case hex, 8 digits for a joaat (an item's key, a part's id) and 16 for a name64
// (a model); LABEL is the text label (hex) and NAME its text in the language the game shows now, or "" when the game has
// none. vicerpf (0.7.0 or newer, found as the vicerpf mods find it) reads them from the player's game files once per
// game build, into %LOCALAPPDATA%\ViceHook\cache\catalog. Returns the JSON's length in bytes and writes it with its 0
// when CAP holds both (call with OUT null to size it); 0 while vicerpf makes the files (the first call starts it, a
// few seconds); -1 for an unknown kind, or when making them failed: catalogGetError says why (its length, 0 while not
// failed). Any thread; names are read from the game's text when asked. Newer than 0.20.0.
VH_API int catalogGet(const char* kind, char* out, int cap);
VH_API int catalogGetError(char* out, int cap);
// From the same catalogues. vehicleModFits: 1 when PART (a part or paint id, as getVehicleParts gives them) suits
// VEHICLE's model, because the model's own metadata names it or no model's does (a common part such as a tyre); 0 when
// only other models name it; -1 when it can't tell (not a vehicle, an unknown part, or the catalogues not made yet: the
// first call starts them, as catalogGet does). Wheel steps count as named, so a rim step fits only the models that offer
// it. addVehiclePart doesn't check this. vehiclePartValue: a wheel step's value by its field hash into OUT, as the
// game's data gives it: VH_PART_RIM_SIZE (0.5 to 0.8), VH_PART_WHEEL_SIZE and VH_PART_WHEEL_WIDTH (changes, mostly
// -0.2 to 0.2), and other fields of camber, spacing and offset steps; FALSE when the part has no such value. Needs
// vicerpf 0.7.0 or newer. vehicleModFits on the script thread, vehiclePartValue any thread. Newer than 0.20.0.
#define VH_PART_RIM_SIZE 0x3D37E0DFu
#define VH_PART_WHEEL_SIZE 0x50A76E0Eu
#define VH_PART_WHEEL_WIDTH 0x96BEECA0u
VH_API int vehicleModFits(Vehicle vehicle, uint32_t part);
VH_API BOOL vehiclePartValue(uint32_t part, uint32_t field, float* out);
// A small square picture of a catalogue entry, for a menu or a shop: KIND "vehicle" or "weapon" and KEY as catalogGet
// gives it, SIZE 16 to 1024 pixels. vicerpf (newer than 0.7.0, `catalog glb`) writes the model from the player's own
// game files and ViceHook draws it, three-quarter from the front on a clear background; the picture is kept in
// %LOCALAPPDATA%\ViceHook\cache\thumbs, so each one is made once (a few seconds the first time). Returns a texture for
// drawImage (0 or more); -2 while it's made (the first call starts it: call again on a later frame, as for createTexture's
// game pictures); -1 for another kind, a key
// that isn't 8 or 16 lower-case hex digits, or when making it failed: thumbGetError gives the last reason. "ped" takes
// the animals so far (vicerpf newer than 0.8.0): for a person vicerpf says why it can't yet, and that's the reason.
// Clothing comes later. Any thread. Newer than 0.21.1 ("ped": newer than 0.27.1).
VH_API int thumbGet(const char* kind, const char* key, int size);
VH_API int thumbGetError(char* out, int cap);
// One vehicle's handling, not its model's (W21). VH_HANDLING_MASS is the car's mass in kg (1565 for a banshee), in the
// car's own physics: a heavier car pulls away slower and is pushed less, and the others of its model keep theirs. The
// game sets a car's mass again every frame while someone drives it, so ViceHook hands the game the set mass there too,
// until vehicleHandlingReset or a plugin reload. The other fields are the values of the game's vehiclehandling.zmt by their
// hash there (the file names them by hash only): setting one gives the vehicle its own copy of its model's handling.
// The game reads that copy for its speed estimate and its AI driving tasks only, not for how the car drives:
// VH_HANDLING_TOP_SPEED, 74.35 m/s for a banshee, changes GET_VEHICLE_ESTIMATED_MAX_SPEED and the speed an AI task
// given after it aims for, but doesn't cap the car. VH_HANDLING_SPEED_CAP is the car's own top speed in m/s (150 for
// every car read so far), in its physics like the mass and held the same way: a car capped at 8 drives no faster than
// 8 m/s. VH_HANDLING_TURN_CAP is how fast the car can turn, in radians a second (6.28, one full turn a second, for a
// banshee), held the same way: capped at 0.5 a car steered fully left turns about 28 degrees a second.
// vehicleHandlingReset puts one vehicle (or, given a null vehicle, every one) back on its model's values. FALSE for a
// field ViceHook doesn't know, a vehicle without handling, a mass of 1 kg or less or a cap of 0 or less. Script
// thread. Newer than 0.21.1 (VH_HANDLING_SPEED_CAP: newer than 0.23.0; VH_HANDLING_TURN_CAP: newer than 0.26.0).
#define VH_HANDLING_MASS 0x4BC594CBu
#define VH_HANDLING_TOP_SPEED 0xB52D7A76u
#define VH_HANDLING_SPEED_CAP 0x03F0E258u
#define VH_HANDLING_TURN_CAP 0xA53EB712u
VH_API BOOL vehicleHandlingSet(Vehicle vehicle, uint32_t field, float value);
VH_API BOOL vehicleHandlingGet(Vehicle vehicle, uint32_t field, float* out);
VH_API void vehicleHandlingReset(Vehicle vehicle);
// Newer than ViceHook 0.19.0 (GetProcAddress for older ones). Script thread (FALSE off it).
// A ped's bone turned on top of its animation, every frame until it is cleared or the plugins reload: X, then Y, then
// Z degrees about the bone's own axes, after the animation's rotation, and the bones under it follow (a turned elbow
// carries the hand). BONETAG is the game's bone tag, as GET_PED_BONE_INDEX takes it: (ElfHash of the upper-case
// name % 0xFE8F) + 0x170, so SKEL_HEAD is 21030 (0x5226), SKEL_R_FOREARM 0xD3AB. Setting the same bone again
// replaces its turn. FALSE for no such ped or bone, 64 bones turned already, or a build ViceHook can't find the pose
// code in (getHookFeature). pedBoneRotationClear gives a bone back to its animation (BONETAG 0: all of that ped's).
VH_API BOOL pedBoneRotationSet(Ped ped, int boneTag, float x, float y, float z);
VH_API void pedBoneRotationClear(Ped ped, int boneTag);
// A ped's bone moved and scaled on top of its animation, every frame until it is cleared or the plugins reload (newer than
// 0.28.0). Script thread. (TX, TY, TZ) is added to the bone's own place in its parent's frame, in metres, and the bone's scale is
// multiplied by (SX, SY, SZ); the bones under it follow, as they follow a turn. An offset is at most 1 m each way and a scale 0.1 to
// 4, and FALSE for a value outside that, no such ped or bone, 64 bones changed already, or a build ViceHook can't find the pose code
// in (getHookFeature "pedBoneTransformSet"). A bone's turn and its transform are separate: setting one leaves the other, and
// pedBoneRotationClear gives back only the turn, pedBoneTransformClear only the transform (BONETAG 0: all of that ped's). The pose
// code is hooked only when the first bone is set, so a plugin that never sets one leaves the game's own code as it is.
VH_API BOOL pedBoneTransformSet(Ped ped, int boneTag, float tx, float ty, float tz, float sx, float sy, float sz);
VH_API void pedBoneTransformClear(Ped ped, int boneTag);

// ---- Spawning -------------------------------------------------------------
// Creates an object, vehicle or ped and waits for it (a few frames): only from a script fiber, as it calls
// scriptWait. Model keys are the game's 64-bit keys (GET_ENTITY_MODEL in the console shows one), not 32-bit
// hashes. FALSE when the game refused it or this game build is unknown; ViceHook.log says why. spawnPed shows the new
// ped (SET_ENTITY_VISIBLE): the game creates it hidden.
VH_API BOOL spawnObject(uint64_t modelKey, Vector3 pos, Object* out);
VH_API BOOL spawnVehicle(uint64_t modelKey, Vector3 pos, float heading, Vehicle* out);
VH_API BOOL spawnPed(uint64_t modelKey, Vector3 pos, float heading, Ped* out);
// Map markers (blips), from a script fiber only (a keyboard handler gets 0/FALSE). mapMarkerAdd puts one at a position, mapMarkerAddForEntity one that
// ViceHook moves to the entity every frame (when the entity is gone it stays at its last place: remove it); both
// return the game's marker id, 0 when the game made none. style is the joaat of a blip style name in lowercase, 0 for
// the pin; the four below were seen drawn on the map and the minimap (2026-12-15), and a style can make a marker
// that is not drawn (BLIP_STYLE_ENEMY, BLIP_STYLE_PLAYER_VISIBLE did). mapMarkerMove (which ends following) and
// mapMarkerRemove take only ids these two returned and say FALSE otherwise. A plugin reload removes every marker.
// Called anywhere else, all five do nothing and return 0/FALSE.
// Since ViceHook 0.10.0 (GetProcAddress for older ones).
#define VH_MARKER_WAYPOINT 0x85C4987Bu   // BLIP_STYLE_WAYPOINT: a green pin
#define VH_MARKER_FRIENDLY 0xFAAB68A9u   // BLIP_STYLE_FRIENDLY: a small blue dot
#define VH_MARKER_OBJECTIVE 0x1857A152u  // BLIP_STYLE_OBJECTIVE: a pink dot
#define VH_MARKER_SAFEHOUSE 0xFA79D23Fu  // BLIP_STYLE_SAFEHOUSE: the safehouse icon, named "Safehouse" on the map
// mapMarkerColour's colours: each is the game's blip modifier that sets that colour and nothing else (its UI colour
// table's RGB in the comment). Newer than 0.16.0.
#define VH_MARKER_COLOUR_RED 0x4A03AC42u        // 216, 48, 58
#define VH_MARKER_COLOUR_GREEN 0x0493C56Cu      // 73, 172, 89
#define VH_MARKER_COLOUR_LIGHT_BLUE 0xBAA4FFB4u // 93, 213, 240
#define VH_MARKER_COLOUR_YELLOW 0x020EAFA0u     // 255, 212, 100
#define VH_MARKER_COLOUR_GOLD 0x1AD05544u       // 250, 183, 8
#define VH_MARKER_COLOUR_ORANGE 0x5496DDC0u     // 171, 82, 21
#define VH_MARKER_COLOUR_PURPLE 0x3B249995u     // 170, 129, 222
#define VH_MARKER_COLOUR_PINK 0x550E9B04u       // 255, 116, 166
#define VH_MARKER_COLOUR_WHITE 0x3E772F40u      // 255, 255, 255
#define VH_MARKER_COLOUR_GREY 0x4BDC0561u       // 136, 136, 136
VH_API int mapMarkerAdd(Vector3 pos, uint32_t style);
VH_API int mapMarkerAddForEntity(Entity entity, uint32_t style);
VH_API BOOL mapMarkerMove(int id, Vector3 pos);
VH_API BOOL mapMarkerRemove(int id);
// A marker's name on the map: label is the joaat of a text label's key (CT_CONTACTS shows "Contacts"), so the
// text is one the game has. FALSE for an id mapMarkerAdd did not give. The game has no return value for it.
VH_API BOOL mapMarkerName(int id, uint32_t label);
// Since ViceHook 0.14.0: a marker's sprite (the icon: a sprite hash; the map then names it after the sprite), its
// colour (a VH_MARKER_COLOUR_*, or any of the game's blip modifiers; 0 back to the style's own: newer than 0.16.0,
// before that it took a COLOR_* hash and changed nothing), and its size (above 0, up to 10).
// The pause map's filter row a marker shows under comes with its style (VH_MARKER_SAFEHOUSE shows under
// Safehouses). mapMarkerInfo reads what the game holds for a marker now: FALSE when it can't (an id it no longer has,
// or getHookFeature("mapMarkerInfo") is 0).
typedef struct VhMarkerInfo {
    uint32_t style, sprite, category;  // category: the filter row's
    float scale;
} VhMarkerInfo;
VH_API BOOL mapMarkerSprite(int id, uint32_t sprite);
VH_API BOOL mapMarkerColour(int id, uint32_t colour);
VH_API BOOL mapMarkerScale(int id, float scale);
VH_API BOOL mapMarkerInfo(int id, VhMarkerInfo* out);
// Pictures of a mod's own where the game shows its own. Newer than ViceHook 0.19.0 (GetProcAddress for older ones).
// Script thread (0/FALSE/-1 off it). The pictures are textures of a texture dictionary the mod streams as a loose file
// through vicerpf's mod loader (loose\<mod>\stream\<dictionary>.ztd in the mods folder, docs/PACKAGE.md; vicerpf mod pack --loose makes one).
// pictureDictionaryLoad asks the game for it: 1 loaded, 0 still loading (ask again on a later frame), -1 the game has
// no dictionary of that name. It stays loaded until the plugins reload, which also undoes everything below.
// mapSpriteAdd gives a sprite of the mod's own for mapMarkerSprite (0 when the dictionary isn't loaded yet);
// mapSpriteSwap answers one of the game's sprites (the joaat of its blip_ name, which the ~BLIP_...~ text icons use
// too) with the mod's texture, and mapSpriteRestore gives it back (0: every sprite, the added ones too).
// uiPictureSwap answers a picture of the game's UI store (its name64 key, as phoneAppAdd's icon takes: a stock phone
// icon, a radio tile) with the mod's texture, and uiPictureRestore gives it back (0: all of them). The UI keeps a
// picture it has made: one already on screen changes when its screen is made again (the phone opened again, the map).
VH_API int pictureDictionaryLoad(const char* dictionary);
VH_API uint32_t mapSpriteAdd(const char* dictionary, const char* texture);
VH_API BOOL mapSpriteSwap(uint32_t sprite, const char* dictionary, const char* texture);
VH_API void mapSpriteRestore(uint32_t sprite);
VH_API BOOL uiPictureSwap(uint64_t key, const char* dictionary, const char* texture);
VH_API void uiPictureRestore(uint64_t key);
// Gives a ped one weapon, as the game's own weapon cheats do, and waits for it (a few frames): only from a script
// fiber. weaponKey is the 32-bit joaat of the uppercase WEAPONSPEC_* name (WEAPONSPEC_PISTOL_SERVICE_DEFAULT,
// 0x63701876, is the Duke 1922), the key HAS_PED_GOT_WEAPON and SET_CURRENT_PED_WEAPON take too. FALSE when the
// game refused it, the ped hasn't got it after the give (a key the game makes no item of; through 0.27.1 that was TRUE) or this build is unknown;
// ViceHook.log says why. Since ViceHook 0.6.0.
VH_API BOOL giveWeapon(Ped ped, uint32_t weaponKey);
// Gives a ped COUNT (1 to 65535) of an inventory item, by the 32-bit joaat of its name, the same way: only from a
// script fiber. TRUE only when the ped got it: a weapon by that key it hadn't had, or more of the item than before;
// FALSE when the game turned the give down, the item didn't reach the ped, or this build is unknown (through 0.19.0 a give turned down was TRUE too); ViceHook.log says why. Since
// ViceHook 0.14.0.
VH_API BOOL giveItem(Ped ped, uint32_t itemKey, int count);
// How many of an inventory item a ped has, by the 32-bit joaat of its item id (not its text label's), as giveItem takes
// it; -1 when it can't be read (a build ViceHook doesn't know). A clothing piece the player owns, one the wardrobe
// shows, counts 1 or more. Script thread (-1 off it). Newer than 0.18.0.
VH_API int itemCount(Ped ped, uint32_t itemKey);
// Grants AWARD (joaat of its name) into the player's inventory, as the game's scripts grant one: whatever its item list
// holds comes into the inventory, its unlocks open, and it stays with the save. The game's own clothing goes this way
// (an award gives a set of pieces). Its transaction id, or 0 when the game's checks refuse it (given already, closed) or
// this build can't (getHookFeature); ViceHook.log says why. Script fiber only. Newer than 0.18.0.
VH_API uint32_t itemAwardGrant(uint32_t award);
// A shop's item list, as the game answers whether a shop offers an item: SHOP is the joaat key of a shop in
// catalog_shop_sp (the gun counter 0x15812A9B), ITEM a catalogue item key, CATEGORY the key of the shop category it is
// listed under. shopItemAdd puts an item in the list, shopItemRemove takes it out (CATEGORY 0: under any), until the
// plugins reload, when the list goes back to the game's. shopItems copies the list into OUT as (item, category) pairs,
// CAP pairs at most, and returns how many the list holds (-1 for no such shop). Script thread. Newer than 0.18.0.
VH_API BOOL shopItemAdd(uint32_t shop, uint32_t item, uint32_t category);
VH_API BOOL shopItemRemove(uint32_t shop, uint32_t item, uint32_t category);
VH_API int shopItems(uint32_t shop, uint32_t* out, int cap);
// The loose streamed files the game registered through vicerpf's mod loader (vicerpf_mods.dll under any name, vicerpf-modloader 0.2.2
// or newer): models, map files, archetype files, clip dictionaries (TYPE 67), each with its name (no folder or
// extension), the game's hashes, the streaming index it reads it by, and FLAGS (1 it replaced a game file of its name,
// 2 it was added). TYPE 0 lists every type. Fills up to CAP into OUT and returns how many there are (0 before the game
// has registered them), or -1 without that loader. Any thread. Newer than 0.18.0.
#define VH_STREAM_CLIP_DICTIONARY 67
typedef struct VhStreamFile {
    char name[256];
    uint32_t hash, type;
    uint64_t key;
    uint32_t index, flags;
} VhStreamFile;
VH_API int streamFiles(uint32_t type, VhStreamFile* out, int cap);
// Every ped, vehicle or object the game has now, from its own entity pools: up to CAP handles into OUT, and how many
// there are (more than CAP when OUT was too small; call with CAP 0 to count). -1 when this game build lacks what it
// needs (getHookFeature("worldGetAll") is 0). Pickups are the ones the game's scripts made (CREATE_PICKUP's), as
// DOES_PICKUP_EXIST and REMOVE_PICKUP take them. Script thread only.
// Since ViceHook 0.14.0.
#define VH_WORLD_PEDS 0
#define VH_WORLD_VEHICLES 1
#define VH_WORLD_OBJECTS 2
#define VH_WORLD_PICKUPS 3
VH_API int worldGetAll(int kind, Entity* out, int cap);
// How full the ped, vehicle or object pool is (VH_WORLD_PEDS, _VEHICLES, _OBJECTS): the entities in it now and how
// many it holds, from the pool's own count (peds 130 of 600 and vehicles 306 of 700 in one run). FALSE for pickups or
// when the pool can't be read. Any thread. Newer than 0.20.0.
// A pool being full is not the limit a script meets first. What a script makes it owns, and in game on build 1.0.2.1
// spawnVehicle stopped after 98 cars and spawnPed after 120 peds (the spawn then waits and fails: "not done after 300
// frames"), the ped pool then with about 370 of 600 slots free. Letting each one go as it is made
// (SET_VEHICLE_AS_NO_LONGER_NEEDED, SET_PED_AS_NO_LONGER_NEEDED) moved the stop: 180 cars (the vehicle pool at about
// 655 of 700, where the game's own traffic keeps it), and 300 peds with no stop yet.
VH_API BOOL poolCapacity(int kind, int* used, int* max);
// What a script owns, against the limit the game stops its spawns at. The game doesn't stop a script at the pool's size but at
// what the script owns as mission entities: on build 1.0.2.1 a script's spawnVehicle stopped after 98 vehicles and spawnPed
// after 120 peds, however empty the pool (the call then waited and failed: "not done after 300 frames"). Letting one go
// (SET_VEHICLE_AS_NO_LONGER_NEEDED) or deleting it takes it off the script's count. spawnVehicle and spawnPed now refuse at
// that count at once, with a line in ViceHook.log, instead of timing out. scriptSpawnCount: how many of KIND (VH_WORLD_PEDS,
// _VEHICLES, _OBJECTS) the calling script owns, and its limit (120 peds, 98 vehicles; 0 for objects: no stop was seen at 200).
// scriptSpawnCounts: every script thread that owns a mission entity in the world (the game's own scripts too), how many of
// each; returns how many (cap 0 counts) or -1 off a script. Script thread only. Newer than 0.21.1.
typedef struct VhScriptSpawns {
    uint32_t thread;  // the script thread's id (GET_ID_OF_THIS_THREAD's, GET_ENTITY_SCRIPT's)
    uint32_t script;  // its script's name hash (GET_HASH_OF_THIS_SCRIPT_NAME's), 0 when the thread is gone
    int vehicles, peds, objects;
} VhScriptSpawns;
VH_API BOOL scriptSpawnCount(int kind, int* count, int* limit);
VH_API int scriptSpawnCounts(VhScriptSpawns* out, int cap);
// Radio stations of a plugin's own. radioStationAdd makes one named NAME (UTF-8) on the radio wheel, keyed
// joaat(lower-case ID) (its hash, returned; 0 when it can't: ViceHook.log says why), with the icon of the game's Symphony
// FM until radioStationIcon gives it another (a UI picture's name64). While the player's radio plays it, ViceHook plays
// the sound files in FOLDER (WAV, MP3, FLAC, WMA, M4A, AAC; by name) one after another with audioPlay; the game itself
// plays nothing on it. radioStationTune puts the player's car radio on a station (the game's or ours; 0 gives the car
// its own choice back); radioStationNow: the station the player's radio plays, 0 for none. A plugin's stations go when
// it is unloaded. Script thread. Newer than 0.23.0. A station's files play only while the radio is switched on
// (newer than 0.26.0; before that they also played with it off). radioStationNow is the selected station, on or off.
VH_API uint32_t radioStationAdd(const char* id, const char* name, const wchar_t* folder);
VH_API BOOL radioStationRemove(uint32_t station);
VH_API BOOL radioStationIcon(uint32_t station, uint64_t icon);
VH_API BOOL radioStationTune(uint32_t station);
VH_API uint32_t radioStationNow();
// The 8 characters of a vehicle's plate, then a NUL (OUT needs room for 9): the game's own plates read like "AH3  76Y", the
// two blanks in the middle sitting under the plate's logo. FALSE when the vehicle has no plate object yet (made a moment
// ago) or the build isn't known (getHookFeature("vehiclePlateGet")). Script thread. Newer than 0.20.0.
VH_API BOOL vehiclePlateGet(Vehicle v, char* out, int cap);
// Gives a vehicle's plate this text: 1 to 8 of A-Z, 0-9 and space (lower case is made upper, short text is padded with
// spaces on the right; keep the 4th and 5th blank for a plate that reads clean). It works only until the game draws the
// plate, about a second after the vehicle is made, so call it right after spawnVehicle returns: later the plate stays as
// it was and this returns FALSE. FALSE too for text that isn't valid or a vehicle that doesn't exist. Script thread.
// Newer than 0.20.0.
VH_API BOOL vehiclePlateSet(Vehicle v, const char* text);
// The update check, off unless the player says yes (ViceHook.ini [updates] check = 1). With it on, ViceHook asks GitHub's
// releases API for its own latest release and for each plugin whose manifest names a repo (version, github and asset under
// [plugin]), once per start and when updatesCheck is called: GET https://api.github.com/repos/OWNER/REPO/releases/latest
// with the User-Agent "ViceHook", nothing else sent, nothing downloaded. With it off no request is made.
// Newer than 0.20.0.
typedef struct VhUpdate {
    char name[64];     // "ViceHook", or a plugin's file name (MyPlugin.asi)
    char current[24];  // the version it is now
    char latest[24];   // GitHub's latest tag as given ("v1.2.3")
    int newer;         // 1 when the latest is newer than the current
    int answered;      // 1 when GitHub gave an answer for it
    char file[128];    // the release file (a plugin's: the first that starts with its asset); "" for none
    char sha256[65];   // that file's SHA-256, 64 hex digits, as GitHub gives it; "" when it gave none
    char url[200];     // the release's page
} VhUpdate;
// 1 yes, 0 no, -1 not asked yet. A yes in ViceMenu.ini's old checkUpdates line is taken over once.
VH_API int updatesState();
// Records the player's answer. Call it only from the player's own choice: a yes lets ViceHook go online.
VH_API void updatesAnswer(BOOL yes);
// Starts a pass. FALSE when the answer isn't yes, a pass is running, or the last one was under a minute ago. ViceHook
// also makes one pass by itself about 15 s after start when the answer is yes.
VH_API BOOL updatesCheck();
// 0 no pass yet, 1 running, 2 done; *requests: how many requests ViceHook has made since it started (0 while the check is off)
VH_API int updatesStatus(int* requests);
// What the last pass found: ViceHook first, then each plugin that names a repo, newer or not. Returns how many (cap 0 counts).
VH_API int updatesList(VhUpdate* out, int cap);
// Spawns a ped as spawnPed does, then puts OUTFIT (from outfitSave) on it. FALSE when either failed (*OUT is set when
// the ped was made). Script fiber only. Since ViceHook 0.14.0.
VH_API BOOL spawnPedOutfit(uint64_t modelKey, Vector3 pos, float heading, uint32_t outfit, Ped* out);

// ---- The game's own HUD ---------------------------------------------------
// Since ViceHook 0.14.0 (GetProcAddress for older ones). Script thread only.
// The objective line at the bottom of the screen: TEXT (UTF-8, 1 to 255 bytes, no control characters) for MS
// milliseconds (0 to 60000; 0 leaves it up). FALSE when the game shows an objective of its own (never replaced) or
// can't; ViceHook.log says why. hudObjectiveClear takes it away again (only words hudObjective put there).
// hudObjectiveGet copies what the line holds now (UTF-8, cut to CAP bytes) and returns its length; -1 when it can't
// be read (getHookFeature("hudObjective") is 0 on a build where ViceHook can't find the line).
VH_API BOOL hudObjective(const char* text, int ms);
VH_API BOOL hudObjectiveClear();
VH_API int hudObjectiveGet(char* out, int cap);
// The game's hint box with BODY and an optional TITLE (UTF-8, up to 255 bytes each, no control characters) for SECONDS
// (above 0, up to 60): the message's id, or 0 when it can't (ViceHook.log says why). hudHintClear takes it down.
// hudMessageStatus: what the game says of the message now (its _GET_MESSAGE_REQUEST_STATUS).
VH_API int hudHint(const char* title, const char* body, float seconds);
VH_API void hudHintClear(int id);
VH_API int hudMessageStatus(int id);
// A subtitle line through the game's own subtitle renderer: TEXT (UTF-8, up to 511 bytes, no control characters) for
// MS milliseconds (1 to 30000). Its handle, or 0 when the game took none. hudSubtitleClear takes it down early.
// hudSubtitleCount: how many subtitles the renderer has given handles to since the game started (-1 can't read).
VH_API uint32_t hudSubtitle(const char* text, int ms);
VH_API BOOL hudSubtitleClear(uint32_t handle);
VH_API int hudSubtitleCount();
// A one-line HUD message of the game's own: VH_NOTICE_TIP (a tip) or VH_NOTICE_TOAST, with TEXT (UTF-8, up to 255
// bytes, no control characters) for SECONDS (above 0, up to 60). Its id, or 0. hudNoticeClear(kind, id) takes it
// down; hudMessageStatus reads a hint's status (type 7) only.
#define VH_NOTICE_TIP 4
#define VH_NOTICE_TOAST 11
VH_API int hudNotice(int kind, const char* text, float seconds);
VH_API void hudNoticeClear(int kind, int id);
// A prompt of the game's own: a button (A on a pad, E on the keyboard) and TEXT (UTF-8, up to 255 bytes, no control
// characters), shown wherever the player is until hudPromptDelete. Its handle, or 0. hudPromptPressed: pressed since the
// game's last prompt update (poll each frame); hudPromptShown: the game still has it.
VH_API int hudPrompt(const char* text);
// The same on another button: CONTROLACTION is the action's hash, as joaat("INPUT_CONTEXT_B") (also _X, _Y; _A is
// hudPrompt's). Several at once, each on its own button, make a choice the player answers with one press. Newer than
// ViceHook 0.15.0 (GetProcAddress for older ones).
VH_API int hudPromptFor(const char* text, uint32_t controlAction);
VH_API BOOL hudPromptPressed(int handle);
VH_API BOOL hudPromptShown(int handle);
VH_API void hudPromptDelete(int handle);
// Text labels: the text the game shows for a label, by the label's 32-bit hash. textLabelSet gives it TEXT (UTF-8, up to
// 511 bytes) wherever the game shows that label, its own labels included, and can change it while it shows; FALSE when
// the text is too long, 256 labels are set already, or this game build's text lookup wasn't found (getHookFeature).
// textLabelClear gives the game's own text back. A plugin's labels are cleared when it is reloaded. textLabelGet copies
// the text the game would show for LABEL now (a plugin's or the game's own) into OUT, and returns its length, 0 for a
// label the game doesn't have. Any thread; newer than 0.15.0 (look them up with GetProcAddress).
VH_API BOOL textLabelSet(uint32_t label, const char* text);
VH_API void textLabelClear(uint32_t label);
VH_API int textLabelGet(uint32_t label, char* out, int cap);

// A row of the plugin's own in the game's pause menu, below Settings (up to 4 rows from all plugins). LABEL (UTF-8, 1 to
// 127 bytes) is what the row says; when the player picks it, the game's own alert page opens with LABEL as its heading,
// TEXT (up to 511 bytes, or null) as its body and a Back button, and FN(id, ctx) runs, on the game's UI thread: keep it
// short. Both texts: no control characters. A row shows the next time the game reads the pause menu's layout, which it
// does when the pause menu first opens in a run (not for every opening): add it from ViceHookOnLoad to have it from the
// start. Its id, or 0 (ViceHook.log says why). pauseRowRemove takes it out; a plugin's rows go when it is unloaded.
// pauseRowInfo: whether pause rows are ready, the row is in the list the game built last, has the focus, how often it was
// picked, and whether its page is open. Newer than 0.28.0 (GetProcAddress).
typedef void (*VhPauseRowFn)(int id, void* ctx);
typedef struct VhPauseRowInfo {
    int ready, inList, focused, opened, pageOpen;
} VhPauseRowInfo;
VH_API int pauseRowAdd(const char* label, const char* text, VhPauseRowFn fn, void* ctx);
VH_API BOOL pauseRowRemove(int id);
VH_API BOOL pauseRowInfo(int id, VhPauseRowInfo* out);

// Texture swaps: the bytes the game reads for a piece of a texture store (data\ttdb\...\*.ttpf), swapped. A read the
// game asks for from the store file STORE (its name, as "ttdb_vehicles.ttpf"; null for any) at file OFFSET of STOREDSIZE
// bytes, that fills SIZE bytes, gets the SIZE bytes at BYTES instead (copied here). Those are the bytes as the game holds them once read: tiled and not compressed, as vicerpf's texture encode
// writes them for each piece. The texture shows them from the next time the game streams it in (a model not loaded yet,
// or loaded again). A store texture is often shared by many models (most vehicle textures are), and the swap shows on
// every model that uses it. Returns the swap's id, or 0 when the game's storage queue couldn't be hooked (ViceHook.log says
// why). textureSwapRemove takes one away; a plugin's swaps go when it is reloaded. Any thread; newer than 0.24.0
// (GetProcAddress).
VH_API int textureSwapAdd(const char* store, uint64_t offset, uint32_t storedSize, uint32_t size, const void* bytes);
VH_API BOOL textureSwapRemove(int id);
// The same for a whole texture from a PNG: the texture KEY (its 64-bit name, as vicerpf names store textures) of the
// store STORE (its path in the game folder, as "data/ttdb/vehicles/ttdb_vehicles.ttpf") gets the picture in the PNG file
// PNG (UTF-8 path, the texture's own width and height). vicerpf.exe makes the bytes (texture encode, vicerpf 0.8.0
// or later), which takes a second or more: call it from a thread of your own or at load, not every frame. Returns an id
// for textureSwapRemove (all the texture's pieces go together), or 0 (ViceHook.log says why). Newer than 0.24.0.
VH_API int textureReplace(const char* store, uint64_t key, const char* png);
// How often the game has read a swap's pieces (all of textureReplace's), or -1 when no swap has that id (removed, or
// its plugin reloaded). Newer than 0.24.0.
VH_API int textureSwapReads(int id);

// For a launcher or loader that maps the game itself, where the module list doesn't show it: BASE is the mapped game
// executable and SIZE its SizeOfImage (64 MB or more). Call it once, after loading ViceHook.dll and before the game's
// first code; ViceHook then uses that image instead of looking for one. FALSE when BASE is no image of SIZE or the
// game image was already found (ViceHook.log says which). Any thread; newer than 0.16.0 (GetProcAddress).
VH_API BOOL gameImageSet(void* base, uint64_t size);
// ---- Outfits, time-cycle and money ---------------------------------------
// Since ViceHook 0.14.0 (GetProcAddress for older ones). Script thread only: from a script fiber.
// A copy of what PED wears now, kept by the game until outfitRelease: an outfit id, or 0 when the game gave none.
VH_API uint32_t outfitSave(Ped ped);
// Puts a saved outfit on PED (any ped: another's look on the player works). Waits for the game to load it (a few
// frames, 5 s at most). FALSE when it can't; ViceHook.log says why (getHookFeature("outfitApply") is 0 when this
// game build lacks the loader ViceHook calls). The outfit stays saved.
VH_API BOOL outfitApply(Ped ped, uint32_t outfit);
VH_API void outfitRelease(uint32_t outfit);
// A ped's whole look: outfitSave keeps every piece the ped wears, those no catalogue names too, and outfitApply of it
// gives the same pieces back (seen in game, 26 of 26). pedsDressed: the peds the game dressed itself during the last
// frame, as it makes them or streams them in, or as its scripts change them (a ped outfitApply dresses isn't counted
// for 3 s after), into OUT (at most CAP): their count, or -1 when this build can't tell. The first call starts watching,
// so it gives 0 until the next frame; from then on ViceHook also raises ped_dressed ({"count":N}) each frame with
// some. Script thread. Newer than 0.22.0.
VH_API int pedsDressed(Ped* out, int cap);
// What a ped wears, piece by piece (newer than 0.27.1). Script thread. pedWorn lists the pieces of PED's look into OUT (at
// most CAP) and returns how many it wears (more than CAP when OUT is short), or -1 when it can't tell: not a ped, a ped with no
// look, or a game build ViceHook doesn't know (ViceHook.log says which). A piece is its item (the joaat of its id, what
// giveItem and itemCount take) and its category (the slot it is worn in: hair, top, trousers and so on). pedWornRemove takes
// one piece off by its item, pedWornRemoveCategories every piece of up to 64 categories. They are TRUE when the pieces are gone
// from the list within a second, FALSE when the ped doesn't wear them or the game didn't take them off. They go through the
// game's own removal, so the ped's look is rebuilt as the game does it. outfitSave, outfitApply and outfitRelease are as before.
typedef struct VhWornPiece {
    uint32_t item;
    uint32_t category;
} VhWornPiece;
VH_API int pedWorn(Ped ped, VhWornPiece* out, int cap);
VH_API BOOL pedWornRemove(Ped ped, uint32_t item);
VH_API BOOL pedWornRemoveCategories(Ped ped, const uint32_t* categories, int count);
// A ped's body controls: the named values the game shapes a body with (fat and muscle of each part, breasts, hips and so on),
// newer than 0.28.0. Script thread. pedBody lists PED's controls into OUT (at most CAP) as an id (the joaat of the control's name)
// and its value now, and returns how many the ped has (more than CAP when OUT is short; with CAP 0 it only counts), or -1 when it
// can't tell: not a ped, a ped with no controls, or a game build ViceHook doesn't know (ViceHook.log says which). pedBodySet sets
// one by its id through the game's own setter and is TRUE when the control reads back as set; FALSE when the ped has no such
// control, the value is not a number from -10 to 10 (ViceHook's own limit), or the game didn't keep it. The game puts back a
// control that its animation drives, so a value may not last.
typedef struct VhBodyControl {
    uint32_t id;
    float value;
} VhBodyControl;
VH_API int pedBody(Ped ped, VhBodyControl* out, int cap);
VH_API BOOL pedBodySet(Ped ped, uint32_t id, float value);
// The game's time-cycle modifier (the look of a place or an effect: joaat of its name, such as "EquipmentNightVision")
// at STRENGTH (1 is full), over the weather, until timecycleClear. From a script fiber it waits until the game has taken
// it on (a frame or two) and is FALSE when the game has no modifier of that name; off one it is TRUE at once.
VH_API BOOL timecycleSet(uint32_t modifier, float strength);
VH_API void timecycleClear();
// One time-cycle variable (joaat of its name, as in GTA V's timecycle files: "postfx_exposure", "light_dir_mult"):
// timecycleVarGet reads this frame's value; timecycleVarSet holds a variable at VALUE every frame, over the weather and
// the modifiers, until timecycleVarClear (0 clears them all) or a reload of the plugins. FALSE for a name this game
// doesn't have, or a build where ViceHook can't find the time cycle (getHookFeature). Newer than 0.17.0.
VH_API BOOL timecycleVarGet(uint32_t var, float* value);
VH_API BOOL timecycleVarSet(uint32_t var, float value);
VH_API void timecycleVarClear(uint32_t var);
// Money in story mode: the wallet (cash on hand, the current character's), Jason's stash, and the two bank accounts
// (BuckMe checking and Family Savings), as the game totals them. -1 when it can't be read (a build ViceHook doesn't
// know). Build 1.0.2.1.
#define VH_MONEY_WALLET 0
#define VH_MONEY_STASH 1
#define VH_MONEY_CHECKING 2
#define VH_MONEY_SAVINGS 3
VH_API int64_t moneyGet(int which);
// Pays AMOUNT (1 to 999,999,999) into the wallet the way the game pays money in, as a transaction of its own; a
// negative AMOUNT takes it out the way the game takes it (FALSE when the wallet has less). Into the stash it is a
// deposit as the game makes one (positive amounts only). Into BuckMe checking it is the game's own deposit, up to
// $16,777,216 at once, from a script fiber, and only once the save has the account (the game opens it at Buck Me, in
// chapter 1; FALSE before that); newer than 0.18.0. Family Savings and taking out of the bank are not done yet (FALSE).
// FALSE when it can't; ViceHook.log says why. Build 1.0.2.1.
VH_API BOOL moneyAdd(int which, int64_t amount);

// ---- Vehicle parts --------------------------------------------------------
// Every look in this game is a part (paint, rims, tints, neon, liveries, body parts, performance parts), each a
// 32-bit id of the game's part catalogue. getVehicleParts writes the parts VEHICLE has now into OUT (at most CAP;
// the parts it came with, the ones from the game's shops, and the ones added since) and returns how many it has,
// or -1 when it can't tell (not a vehicle, unknown game build: ViceHook.log says why). addVehiclePart puts a part
// on as the add-a-part native (_0xF8D9720AB9633C40) does, replacing the part in its slot, and also takes the parts
// that native refuses (the ones a preset such as a paint, a neon kit or a trim stands for, which getVehicleParts
// lists). removeVehiclePart takes a part off, those too (the remove native _0xBAF45734DD937C4E refuses them). Both are
// FALSE when the id is not a part. A change shows a frame later. Script thread only (off it -1 or FALSE). Since ViceHook 0.9.0: look them
// up with GetProcAddress to also run under older builds.
VH_API int getVehicleParts(Vehicle vehicle, uint32_t* out, int cap);
VH_API BOOL addVehiclePart(Vehicle vehicle, uint32_t part);
VH_API BOOL removeVehiclePart(Vehicle vehicle, uint32_t part);
// Paint by RGB, to the nearest colour the game has. This game has no custom RGB: a car's paint is a part that stands for one
// colour of the game's palette, and a colour of your own is a palette entry of your own added through vicerpf's mod loader
// (docs/PAINT.md). paintNearest finds, in SLOT (1 to 5: Paint 1 to Paint 5, as ViceMenu's Looks names them), the paint part
// whose colour is nearest to RGB (0xRRGGBB) and touches nothing; vehiclePaintNearest then puts that part on VEHICLE as
// addVehiclePart does. *PART gets the part's id, *COLOUR the colour it stands for (0xRRGGBB) and *DISTANCE how far that is from
// RGB, as CIE76 delta E (0 is the same colour, about 2 the least an eye tells apart, 100 black against white); each may be
// null. Slots 1 to 3 hold 250 colours each, slot 4 59 and slot 5 21 (build 1.0.2.1; the table is the game's own data, ViceHook
// carries it). Slot 1 colours the body (seen in game 2026-12-19); what the other slots colour is not named here. FALSE for a slot
// outside 1 to 5 (the outputs are left alone); vehiclePaintNearest is also FALSE when addVehiclePart is (the outputs are
// set whenever a colour was found). paintNearest any thread; vehiclePaintNearest script thread only. Newer than 0.26.0.
VH_API BOOL paintNearest(int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance);
VH_API BOOL vehiclePaintNearest(Vehicle vehicle, int slot, uint32_t rgb, uint32_t* part, uint32_t* colour, float* distance);

// ---- Story ----------------------------------------------------------------
// Runs the story cheat "playercash" (+$250,000; the carried cash stops at its cap). From a script fiber (off the script thread: FALSE). FALSE when
// it did not run (unknown game build, no cheat object yet); ViceHook.log says why. Since ViceHook 0.5.0: a
// plugin that should also run under older builds looks it up with GetProcAddress.
VH_API BOOL addStoryCash();
// The console's `flow` command (README: "Native console"): LINE is what follows "flow" ("" for the status,
// "active 300", "pass 0x1234ABCD", "arm 0x1234ABCD"). Its output lines go into OUT, separated by '\n' and cut to
// CAP bytes. Returns 1 when no output line is an error. Build 1.0.2.1 only; script thread only (from a script
// fiber; off the script thread it returns 0 and says so in OUT). Since ViceHook 0.6.0: look it up with GetProcAddress to also run under older builds.
VH_API int flowRun(const char* line, char* out, int cap);
// The story flow's state without reading flowRun's English lines: running is the flow controller's IsRunning (what
// `flow ctl` shows), ticking is FALSE while the game holds the runner (in the live tests: for as long as a mission was
// in progress; `flow pass` and `flow post` then answer "the runner is paused") and while the flow is stopped, busy is
// TRUE while a flow jump runs, activeNodes is how many nodes are active. FALSE, OUT all zero, when the flow can't be
// read: an unknown game build, no flow yet (still loading), or a frame whose script thread doesn't run the story
// program (try again the next frame). Each call searches the script heaps for the flow, as every `flow` command does:
// ask a few times a second, not every frame. ViceHook.log says why a call failed, once per reason.
typedef struct VhFlow {
    BOOL running, ticking, busy;
    int activeNodes;
} VhFlow;
VH_STATIC_ASSERT(sizeof(VhFlow) == 16, "VhFlow keeps its size for good");
VH_API BOOL getFlowState(VhFlow* out);
// StopFlow (RUN FALSE) or StartFlow (RUN TRUE), as `flow stop` and `flow start`; TRUE when IsRunning then reads as
// asked (nothing is called when it already does). Unlike the console it refuses, FALSE, to start while ticking is
// FALSE (StartFlow under a mission in progress forces the runner on: the game then stopped autosaving) unless its own
// last call stopped the flow while it ticked (a stop clears ticking too) and nothing started it since, and to do
// either while busy. So it starts a flow it stopped, not one `flow stop` or the game stopped, nor one it stopped during
// a mission. FALSE too whenever getFlowState would be.
VH_API BOOL setFlowRunning(BOOL run);
// The active nodes' ids (what `flow active` lists) into OUT, at most CAP; returns how many are active, or -1 when the
// flow can't be read (as getFlowState, but any frame of the script thread will do). OUT may be null to count. The
// three: build 1.0.2.1 only (gameStoryKnown), script thread only (from a script fiber; off it FALSE or -1). Since ViceHook 0.10.0
// (GetProcAddress for older ones).
VH_API int getFlowActiveNodes(uint32_t* out, int cap);

// ---- Events ---------------------------------------------------------------
// One bus for plugins and ViceMenu's Lua mods (vh.on, vh.emit). An event is a NAME, 1 to 128 bytes of letters, digits
// and _ : . -, with a UTF-8 text, JSON by convention, up to 32 KiB. eventEmit queues it, from any thread, and returns
// FALSE for a bad name or text, or when 1,024 events already wait; null JSON is sent as "null". At the start of the
// next tick, on the script thread, every handler subscribed to that name, or to "*" (every event), is called with it,
// in the order the events were emitted. A handler runs as its module's script: it may call natives but not
// scriptWait. Its two strings are valid only during the call. A handler that faults is unsubscribed and named in
// ViceHook.log. A plugin's subscriptions go when it is unloaded (a reload). eventSubscribe returns an id over 0, or 0
// for a bad name or a null handler.
// ViceHook raises these itself, with "{}" unless said: player_spawned (a new player ped, or alive again),
// player_died, entered_vehicle, left_vehicle, wanted_changed ({"level":N,"was":M}), mission_started and
// mission_ended (the story flow's runner held and let go: build 1.0.2.1 only), save_started and save_done (the
// free-roam autosave; not a save from the pause menu), ped_dressed ({"count":N}, once pedsDressed has been called). ViceMenu raises menu_opened and menu_closed, and its Lua host
// mod_loaded ({"mod":"<folder>"}) and mods_reloading. Since ViceHook 0.12.0 (GetProcAddress for older ones).
typedef void (*VhEventHandler)(const char* name, const char* json, void* ctx);
VH_API int eventSubscribe(HMODULE module, const char* name, VhEventHandler handler, void* ctx);
VH_API BOOL eventUnsubscribe(int id);
VH_API BOOL eventEmit(const char* name, const char* json);

// ---- Menu pages -----------------------------------------------------------
// Pages of a plugin's own in the menu, without drawing one: ViceMenu shows them under Plugins, and any other menu that
// reads this registry can too. menuPageAdd gives a page id over 0 (0: a bad title, 1 to 128 bytes). menuItemAdd adds
// an item and gives its index (-1: a bad item or page). The item is copied: its strings may go after the call.
//   ACTION  select calls CALLBACK (value 0)
//   TOGGLE  on and off; VALUE 0 or 1. Each change calls CALLBACK with the new value
//   CHOICE  one of OPTIONS ('\n' between them); VALUE the index
//   SLIDER  a number from MIN to MAX in steps of STEP; VALUE where it starts
//   LINK    opens page LINK (made before it)
//   INFO    a line to read
// menuItemSet changes a toggle's, choice's or slider's value from the plugin. menuPageOpen asks the menu to open a
// page. A callback runs on the script thread as the plugin's script (natives yes, scriptWait no); one that faults
// removes its page and is named in ViceHook.log. A plugin's pages go when it is unloaded (a reload).
// The rest are for a menu that draws the registry: menuRegistryVersion changes whenever a page or value changes;
// menuPageList, menuPageInfo and menuItemInfo read it (item strings are copied into LABEL and OPTIONS, its callback
// left out); menuItemUse is the player using an item (VALUE the new value), menuTakeOpen the page a plugin asked to
// open, once. Since ViceHook 0.12.0 (GetProcAddress for older ones).
#define VH_ITEM_ACTION 0
#define VH_ITEM_TOGGLE 1
#define VH_ITEM_CHOICE 2
#define VH_ITEM_SLIDER 3
#define VH_ITEM_LINK 4
#define VH_ITEM_INFO 5
typedef void (*VhMenuCallback)(int page, int item, int value, void* ctx);
typedef struct VhMenuItem {
    uint32_t size;  // sizeof(VhMenuItem)
    int kind;       // VH_ITEM_*
    const char* label;
    const char* options;
    int value, min, max, step;
    int link;
    VhMenuCallback callback;
    void* ctx;
} VhMenuItem;
VH_API int menuPageAdd(HMODULE module, const char* title);
VH_API int menuItemAdd(int page, const VhMenuItem* item);
VH_API BOOL menuItemSet(int page, int item, int value);
VH_API BOOL menuPageOpen(int page);
VH_API uint32_t menuRegistryVersion();
VH_API int menuPageList(int* ids, int cap);
VH_API int menuPageInfo(int page, char* title, int cap);
VH_API int menuItemInfo(int page, int item, VhMenuItem* out, char* label, int labelCap, char* options, int optionsCap);
VH_API BOOL menuItemUse(int page, int item, int value);
VH_API int menuTakeOpen();

// ---- Saves ----------------------------------------------------------------
// Holds the game's own saves for MS more milliseconds; 0 lets them go. Held: its scripts' _QUEUE_SAVEGAME_OPERATION
// calls (ops 0 and 1, in-memory story saves) and the free-roam autosave _0xC558FB942845F764, which writes the story
// save SARC0015 "(Autosave) ...". Not held: a save made from the pause menu. Call it every frame while saves must
// wait: the hold lapses by itself. A save asked for while held is not lost: ViceHook makes it at the end of the first
// tick the hold is off (one the game refuses is tried again each tick and dropped after 10 s). Returns the saves
// waiting (bit 0: op 0, bit 1: op 1, bit 2: the autosave), or 0xFFFFFFFF when neither native could be hooked.
// Plugin calls to the natives are never held. Script thread only (off it: 0xFFFFFFFF, the hold unchanged). One holder: the last call wins. ViceMenu holds
// while its Change model is in use (until the player is their own character again): don't call it then.
VH_API uint32_t holdGameSaves(DWORD ms);
// Forgets the held saves in BITS (as holdGameSaves returns them): they are not made when the hold ends. For a holder
// whose reason went away without it, e.g. the game itself switched the player while the save waited. Any thread.
VH_API void dropHeldSaves(uint32_t bits);
// 1 while the free-roam autosave is queued or being written (it reads the player some frames after it is queued),
// 0 when it is not, -1 when ViceHook can't tell (its engine pattern autosave_job was not found). Any thread.
// The three: since ViceHook 0.9.1 (GetProcAddress for older ones).
VH_API int autosaveRunning();
// WATCHER is called after each call a game script makes to native ID, on the game thread that made it, with the
// arguments as passed (ARGS, ARGC cells) and the result cells (RET; null for a native that returns nothing). A pointer
// argument still points at the game's buffer, filled by then: this is how a plugin reads what a native gave a game
// script. Calls by ViceHook and plugins are not shown. The game runs its scripts on several worker threads, so a
// watcher can run on several threads at once, while the plugin's own script runs: guard what it shares with them (an
// atomic, or a lock held only for a copy). It must return at once: no natives (refused there, nothing happens), no
// waiting, no locks a script fiber holds for long. It must not write through ARGS, RET or the pointers in them. A
// watcher that faults is dropped (logged). Up to four watchers per native; the same one twice is one. FALSE when the
// native is unknown, is PLAYER_PED_ID (ViceHook's own hook), or can't be hooked. A reload forgets every watcher:
// register again from ScriptMain. Script thread only (from a script fiber; off it FALSE). Since ViceHook 0.10.0 (GetProcAddress for
// older ones).
typedef void (*NativeWatcher)(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret);
VH_API BOOL nativeWatch(uint64_t id, NativeWatcher watcher);

// ---- Script access -------------------------------------------------------
// The game's running scripts (story mode), from a script fiber; build 1.0.2.1. Newer than 0.18.0.
// scriptList: the running script threads' ids and their scripts' 32-bit name hashes (HASHES may be null), up to CAP;
// returns how many are running (more than CAP when some didn't fit), -1 off a script fiber or on a build ViceHook
// doesn't know.
VH_API int scriptList(uint32_t* ids, uint32_t* hashes, int cap);
// Where a running script's statics are: those of MODULE (a program's 32-bit name hash) as the thread THREADID sees
// them, or with MODULE 0 those of the thread's own script. NULL when the thread isn't running or doesn't use MODULE.
// The memory is the game's and changes as the script runs: read it on a script fiber. Any thread.
VH_API void* scriptStatics(uint32_t threadId, uint32_t module);
// Calls the script function at OFFSET (its code offset) in PROGRAM (a program's 32-bit name hash, which the script
// ViceHook runs in must import) with ARGC argument cells, and copies RETC result cells (up to 16) to RET. FALSE when it
// can't, or the function faulted or didn't return; after that ViceHook refuses every later script call (the game's
// script thread may be left mid-call: reload the game). Script fiber only.
VH_API BOOL scriptFunctionCall(uint32_t program, uint32_t offset, const uint64_t* args, int argc, uint64_t* ret, int retc);
// Runs one native as if the script thread THREADID called it (natives that ask "which script is this", such as
// GET_HASH_OF_THIS_SCRIPT_NAME and GET_ID_OF_THIS_THREAD, answer for that thread), with ARGC argument cells (up to 32)
// and RETC result cells (up to 4). FALSE when the thread isn't running, the native isn't in this build, or it faulted.
// Script fiber only.
VH_API BOOL scriptNativeAs(uint32_t threadId, uint64_t native, const uint64_t* args, int argc, uint64_t* ret, int retc);

// ---- The in-game phone ------------------------------------------------------
// A tile of the plugin's own on the phone's home screen, after the game's, each time the phone is opened from now
// on (a phone that is open shows it the next time). ID is the app id the tile carries: the game sends it on the
// CELLPHONE script event channel when the tile gets focus (ITEM_FOCUSED), so pick one no game app has (theirs are the
// joaat of names such as "camera"). ICON is the name64 of a tiled texture's name (APP_ICON_CAMERA's is
// 0xC25D6A6B7CA1E49F). The game knows nothing else about the app: it shows no name for it, and selecting it opens
// nothing unless the plugin (or a UI mod) reacts to the focus and select events itself. Adding an id again changes
// its icon. Up to six tiles, and only while the home screen has room (16 with the game's own). FALSE when ID is 0, six
// are added, or this game build lacks what it needs. A reload removes every tile: add again from ScriptMain. This
// creates objects in the game's script memory when the phone opens; if the game's list is not as ViceHook expects,
// nothing is added and ViceHook.log says so once. Script thread only (from a script fiber; off it FALSE); phoneAppRemove
// and phoneAppShown any thread. Since ViceHook
// 0.10.0 (all three; GetProcAddress for older ones).
VH_API BOOL phoneAppAdd(uint32_t id, uint64_t icon);
// Takes the tile off again (from the next time the phone opens). FALSE when ID was not added.
VH_API BOOL phoneAppRemove(uint32_t id);
// How many times ViceHook has put the tile ID in the phone's list since it was added (once per phone open), -1 when
// ID is not added. 0 after the phone was opened means the list was not as expected: the tile is not there.
VH_API int phoneAppShown(uint32_t id);
// The ids of the game's own tiles on the phone's home screen, as the list was last seen (the game builds it each time the
// phone opens; tiles that plugins added with phoneAppAdd are left out): up to CAP of them into OUT, and how many there are,
// so call it with CAP 0 to count. 0 until the phone has been opened. -1 when this build's phone isn't known or this isn't
// the script thread (the first call starts the looking, so it needs the script thread). The ids are the joaat of names
// such as "camera" and "settings". A reload stops the looking: call again from ScriptMain. Newer than 0.25.0.
VH_API int phoneHomeApps(uint32_t* out, int cap);
// The game's own tiles on the phone's home screen with their flags words, copied together so an id always has its own flags:
// up to CAP of each into IDS and FLAGS (the order of phoneHomeApps), and how many tiles there are (call it with CAP 0 to
// count). Bit 0, VH_PHONE_TILE_BADGE, is set when the tile carries the red notification badge (a new text, fitness or social
// media notice); the other bits are not known. 0 and -1 as phoneHomeApps. Script thread for the first call. Newer than 0.26.0.
#define VH_PHONE_TILE_BADGE 1
VH_API int phoneHomeStatus(uint32_t* ids, uint32_t* flags, int cap);
// A counter that changes each time the phone's home list is rebuilt (the phone was opened again) or one of its tiles changes (a badge came or
// went), so a plugin can tell a new grid from the same one. 0 and up; -1 when this game build's phone isn't known or this isn't the script thread
// for the first call (it starts the looking, as phoneHomeApps). Newer than 0.27.1.
VH_API int phoneHomeGeneration();
// The app id of the tile that last had focus on the phone's home screen, 0 when none has been seen (or the phone is not known).
// It stays on that tile while the phone is in one of its apps. The first call starts the looking, as phoneHomeApps. ViceHook also
// emits the event "phone_select" with {"focused":ID,"item":N,"home":BOOL} each time the player chooses an item of the phone
// (ITEM_SELECTED on the CELLPHONE channel; HOME is true when the item last focused was a home tile), once the looking has started. Script thread for the first call, any thread after. Newer than 0.25.0.
VH_API uint32_t phoneFocusedApp();
// A screen of the plugin's own on the in-game phone. LAYER is a recorded layer (layerBegin, the drawing calls, layerEnd): it is
// drawn on the phone's own screen while the phone is open, over what the game draws there, in the game's frame. The
// screen is a 512 x 1024 picture: x and y of the layer run 0 to 1 across and down it, and a text size of 0.03 is 30 pixels.
// Colours blend as anywhere else, so a box that isn't opaque lets the game's screen show through. Record the layer again
// and the screen changes (a few ms later). LAYER 0 gives the game's own screen back. FALSE for a layer that isn't there,
// or when the game's phone can't be drawn on here (the first call puts the hooks in, and ViceHook.log says what it
// found). One layer at a time: the last call wins. Any thread. Newer than 0.23.0.
VH_API BOOL phoneScreenShow(int layer);
// Whether the phone's screen was drawn in the last moments, so whether the phone is open. FALSE until the phone has been
// seen after the first call to this or to phoneScreenShow (that call starts the looking). Any thread. Newer than 0.23.0.
VH_API BOOL phoneScreenOpen();

// ---- Sound ----------------------------------------------------------------
// Sound files through Windows (XAudio2), not the game's own mixer, so the game's volume settings don't change them.
// Any thread. Since ViceHook 0.14.0 (GetProcAddress for older ones). A reload stops every sound: play again from
// ScriptMain.
// Plays the file at PATH (WAV, MP3, and what else Windows reads: AAC, FLAC, WMA; up to about 12 minutes) at VOLUME 0
// to 1, again and again with LOOP. It plays once it is decoded, a moment for a long file. An id above 0, or 0 when it
// can't start (audioError says why: no such file, or a Windows without sound; an N edition needs the Media Feature
// Pack). A file that isn't a sound plays nothing: audioPlaying turns 0 and ViceHook.log says why.
VH_API int audioPlay(const wchar_t* path, float volume, BOOL loop);
// The same at POS in the world, heard from the game camera: VOLUME at POS, falling in a straight line to silence RANGE
// metres away (above 0). ViceHook sets it each frame; it is silent until the first.
VH_API int audioPlayAt(const wchar_t* path, Vector3 pos, float range, float volume, BOOL loop);
// Why this thread's last audioPlay or audioPlayAt gave 0 (UTF-8 into OUT, cut to CAP bytes; returns the whole length).
VH_API int audioError(char* out, int cap);
// Stops it. FALSE when ID isn't a sound.
VH_API BOOL audioStop(int id);
// Its volume, 0 to 1 (for audioPlayAt, the volume at POS). FALSE when ID isn't a sound.
VH_API BOOL audioVolume(int id, float volume);
// 1 playing or still decoding, 0 done or failed, -1 not a sound (stopped, or never one).
VH_API int audioPlaying(int id);
// How many samples it has played and the volume it plays at now (for audioPlayAt, after the distance). FALSE when ID
// isn't a sound.
VH_API BOOL audioState(int id, uint64_t* samplesPlayed, float* volume);
// Moves a sound from audioPlayAt to POS, heard from there from the next frame. FALSE when ID isn't a sound or is
// one from audioPlay. Any thread. Newer than ViceHook 0.15.0 (GetProcAddress for older ones).
VH_API BOOL audioMove(int id, Vector3 pos);

// ---- The game's frame ------------------------------------------------------
// Drawing with Direct3D 12 in the game's own frame, before it is presented: what a game capture records. Since
// ViceHook 0.14.0 (GetProcAddress for older ones). FN is called once a frame on the thread that presents (a layer's
// render thread, not the script thread), with an open command list whose render target is the back buffer (viewport
// and scissor set to it). Record into it and return: ViceHook runs it before the game's picture goes out. Don't wait
// in FN, and don't close or execute the list. INFO is valid during the call only. A callback that faults is removed,
// and those of a plugin go when it is unloaded. presentSeen tells whether a frame went through the hook in the last
// 2 s: under a layer whose swap chain isn't dxgi.dll's, none does.
typedef struct VhPresent {
    uint32_t size;      // sizeof(VhPresent)
    void* swapChain;    // IDXGISwapChain3*
    void* queue;        // ID3D12CommandQueue*, the swap chain's
    void* device;       // ID3D12Device*
    void* commandList;  // ID3D12GraphicsCommandList*, open; the back buffer is in D3D12_RESOURCE_STATE_RENDER_TARGET
    void* backBuffer;   // ID3D12Resource*
    uint64_t rtv;       // D3D12_CPU_DESCRIPTOR_HANDLE.ptr of a render target view of it (set on the list)
    int width, height;  // the back buffer's
    uint32_t format;    // its DXGI_FORMAT
} VhPresent;
typedef void (*VhPresentFn)(const VhPresent* info, void* ctx);
// An id above 0, or 0 when the swap chain's Present can't be hooked here. Any thread.
VH_API int presentRegister(VhPresentFn fn, void* ctx);
VH_API BOOL presentUnregister(int id);
VH_API BOOL presentSeen();
// Saves the game's frame as a PNG at PATH (UTF-8: absolute, or relative to ViceHook's folder; it must end in .png and
// its folder must exist; an existing file is replaced). The frame is taken when the game next presents it, so this
// returns at once with a request id above 0, or 0 when it is refused (no swap chain ViceHook hooks, a bad path, or 8
// requests waiting; ViceHook.log says which). OVERLAY FALSE gives the game's picture alone, as it is before ViceHook's
// overlay and the plugins' present callbacks draw; TRUE has those in it too (in_frame drawing). Any thread. Newer than
// 0.20.0.
VH_API int captureScreen(const char* utf8Path, BOOL overlay);
// 0 while the request waits, 1 once the file is written, -1 when it failed or no frame took it in 10 s (or no such id).
// A file is complete only at 1. Any thread.
VH_API int captureScreenState(int id);

// ---- Misc -----------------------------------------------------------------
// Everything in this part takes any thread, except setHookKey.
// The game executable's PE timestamp (1794606036 = Xbox Series 1.0.2.1).
VH_API uint32_t getGameVersion();
// Since ViceHook 0.9.1 (GetProcAddress for older ones): the build's name ("Xbox Series 1.0.2.1"), "" for a build
// ViceHook does not know (UTF-8 into OUT, cut to CAP bytes; returns the whole length); and whether ViceHook knows
// this build's story programs (the flow commands, story cash).
VH_API int getGameBuildName(char* out, int cap);
VH_API bool gameStoryKnown();
// Whether an export works in this game, not only whether it is there: 1 when it does, 0 when this ViceHook has it but
// it can't work here (an engine function it needs wasn't found in this game build, the story programs' layout is
// unknown, or ViceHook stood down), -1 when NAME is not an export of this ViceHook. Ask from a script, once the game
// has started: the answer is 0 for those exports before ViceHook has searched the game. Any thread. Since ViceHook
// 0.12.0 (GetProcAddress for older ones).
VH_API int getHookFeature(const char* name);
// ViceHook's own version, 0xMMmmpp.
VH_API uint32_t getHookVersion();
// Writes a line to ViceHook.log.
VH_API void logLine(const char* utf8);
// Address of the mapped game image (for advanced plugins).
VH_API void* getGameBase();
// Reads SIZE bytes at ADDRESS into OUT; FALSE, and nothing read, when any of it is not readable memory (not committed,
// a guard page, no access) or a fault happens anyway. memWrite writes IN there, only into committed data pages that
// are writable as they are (never code: ViceHook changes no page's protection), and FALSE while ViceHook stands down.
// Neither crashes on a bad address. At most 64 MB a call. Any thread. Since ViceHook 0.12.0 (GetProcAddress for older
// ones).
VH_API BOOL memRead(const void* address, void* out, size_t size);
VH_API BOOL memWrite(void* address, const void* in, size_t size);
// Hooks: hookInstall puts DETOUR in front of the function at TARGET (MinHook's inline detour) and sets *ORIGINAL to a
// pointer that calls the function as it was. With EXPECTED (up to 64 bytes) the hook is made only when the bytes at
// TARGET are those: a check that the game build is the one the plugin knows. Returns an id over 0, or 0: refused
// while ViceHook stands down, a bad argument, the bytes differ, or TARGET is already hooked through this function.
// hookRemove takes one away. A plugin's hooks are removed when it is unloaded (a reload), before its DLL goes. Any
// thread. patternFind looks for PATTERN ("48 8B 05 ? ? ? ? C3": two hex digits a byte, ? or ?? for any byte, at least
// 4 fixed bytes, at most 256) in the game image's code and returns the first match, or null; COUNT (may be null) gets
// how many (up to 16). getGameImage gives the game image's start and, in SIZE, its size. Since ViceHook 0.12.0.
VH_API int hookInstall(HMODULE module, void* target, void* detour, void** original, const void* expected, int expectedSize);
VH_API BOOL hookRemove(int id);
VH_API void* patternFind(const char* pattern, int* count);
VH_API void* getGameImage(size_t* size);
// Game functions and fields by name, so a plugin keeps no offsets of one build. Newer than ViceHook 0.19.0
// (GetProcAddress for older ones). gameFn gives an engine function or global by a name that stays the same when its
// pattern changes ("uilog.objective.set", "world.pool.vehicles"; the list is in docs/PLUGINS.md), or null when this
// build doesn't have it. Any thread. A field ("vehicle.top_speed_modifier") is read out of the code of a native that
// uses it, with the bytes around it checked, the first time one is asked for: gameFieldInfo says what it is in OUT
// and returns 1, or 0 with the reason when this build's code differs ("unavailable: ..."), or -1 for a name that isn't
// a field. Any thread. gameFieldGet and gameFieldSet read and write it in entity E (a vehicle or a ped, as its name
// says); FALSE when the field is unavailable or E isn't one. A write is the raw field: the game's own checks don't run.
// A field of the world ("weather.snow_level") belongs to no entity: E is ignored, give Entity{}.
// Script thread (they call the game's lookups).
VH_API void* gameFn(const char* name);
VH_API int gameFieldInfo(const char* name, char* out, int cap);
VH_API BOOL gameFieldGet(Entity e, const char* name, double* value);
VH_API BOOL gameFieldSet(Entity e, const char* name, double value);
// Keys and pad combos in use, so two mods that want the same keys are told. Newer than ViceHook 0.19.0
// (GetProcAddress for older ones). Any thread. inputClaim says MODULE uses KEYS (1 to 3 virtual-key codes held
// together, a pad button as VK_GAMEPAD_*; Alt, Shift and Ctrl are VK_MENU, VK_SHIFT and VK_CONTROL) for LABEL, as
// OWNER (null for the module's file name; a Lua host gives the mod's). It returns an id over 0, or 0 for bad keys.
// Claiming takes no key from anyone: when another claim, ViceHook's own keys or the running runner's have exactly
// the same keys, ViceHook.log says so. inputConflicts gives how many there are for claim ID, with who in OUT (-1 for
// no such claim). inputClaimsText is every claim, then ViceHook's and this runner's keys, then the other runners',
// one a line, sections apart by a "--" line (ViceMenu's Keys in use page). A plugin's claims go when it is unloaded.
VH_API int inputClaim(HMODULE module, const char* owner, const int* keys, int count, const char* label);
VH_API void inputRelease(int id);
VH_API int inputConflicts(int id, char* out, int cap);
VH_API int inputClaimsText(char* out, int cap);
// Who has input (B30): one stack of owners for keyboard, mouse and pad, so two menus open at once don't both take a key.
// A menu or window pushes an owner when it opens and pops it when it closes; only the owner on top gets input. While
// there is one, ViceHook keeps from the game what the top owner's BLOCK asks (VH_BLOCK_* above, every frame, as
// blockGameInput), and a plugin with an owner in the stack that isn't the top one gets no key presses in its keyboard
// handler (releases still come) and reads no buttons, sticks, clicks or wheel through getPadState and getMouseState. A
// plugin with no owner in the stack is left alone (its hotkeys still work). Ask inputOwnerIsTop before acting on input
// when one plugin has more than one owner (a menu and its own popup). inputOwnerPush returns the owner's id (1 and up), 0
// for no NAME (up to 100 bytes) or 64 owners already; NAME shows in ViceHook.log. inputOwnerPop takes it out wherever it
// is in the stack: FALSE for an id that isn't there. inputOwnerTop gives the top owner's id and NAME (0 and "": the game
// has input). A plugin's owners go when it is unloaded. Any thread. Newer than 0.20.0.
VH_API int inputOwnerPush(HMODULE module, const char* name, uint32_t block);
VH_API BOOL inputOwnerPop(int id);
VH_API BOOL inputOwnerIsTop(int id);
VH_API int inputOwnerTop(char* name, int cap);
// Shared entity ownership (B32): a tag on an entity saying which mod made it or uses it, so cleanup tools and other menus
// can leave other mods' entities alone, or ask first. Tagging is only saying: nothing stops anyone deleting the entity.
// entityOwnerSet tags ENTITY with OWNER (up to 64 bytes; a second call replaces it; null or "" takes the tag off):
// FALSE for no such entity, an owner over 64 bytes, 4096 tagged already, or "" on an untagged one. A tag stays while
// its entity exists, also after its plugin is unloaded; tags of entities that are gone are dropped each second, so a
// handle the game gives out again isn't still tagged. entityOwnerGet writes the owner (cut to CAP with its 0) and
// returns its whole length, 0 for none. entitiesOwnedBy fills OUT (up to CAP) with the entities OWNER tagged (null or
// "": every tagged one) and returns how many there are. Script thread (FALSE, 0 off it). Newer than 0.20.0.
VH_API BOOL entityOwnerSet(Entity entity, const char* owner);
VH_API int entityOwnerGet(Entity entity, char* out, int cap);
VH_API int entitiesOwnedBy(const char* owner, Entity* out, int cap);
// For a bug report, since ViceHook 0.9.0: the natives bound in this game; the layer ("larp (larp.exe; game image
// larp-image-....dll)"); ViceHook.log's full path. The texts are UTF-8 into OUT, cut to CAP bytes; they return the
// whole length.
VH_API int getNativeCount();
VH_API int getLayerName(char* out, int cap);
VH_API int getLogPath(char* out, int cap);
// Since ViceHook 0.9.0: which engine functions and globals found by byte pattern (pin, unpin, script_call, newobj,
// the GC heap globals, since 0.9.1 the autosave job) resolved in this game: "7 of 7 engine patterns resolved", or
// "...; not found: NAME, ...". UTF-8 into OUT, cut to CAP bytes; returns the whole length.
VH_API int getPatterns(char* out, int cap);

// Plugins, since ViceHook 0.9.0 (look them up with GetProcAddress to also run under older ones).
// Reloads every plugin, as Insert does: at the end of this tick, after the scripts ran. Any thread. The plugin that
// asks is reloaded too: its script ends (its fiber is deleted) and its DllMain gets DLL_PROCESS_DETACH. Call it on a
// user's request, never from DllMain or every time a script starts: that would reload every plugin over and over.
// A request made while a reload is loading the plugins is dropped.
VH_API void pluginsReload();
// HANDLER runs once, just before a reload (Insert, the console's `reload`, pluginsReload) unloads the plugin MODULE: on
// the script thread, before the plugin's script is ended and its DLL_PROCESS_DETACH, so it can put the game back as it
// found it (delete what it spawned, switch off what it switched on). Natives and the script-thread exports work in it.
// It runs inside the game's frame, between two scriptWait calls of the plugin's own script: it must return within a few
// milliseconds and can't wait. scriptWait returns at once in it, so the exports that wait (the spawn functions,
// giveWeapon) are refused there (FALSE), and it must not wait on a lock or a thread either. A handler that faults is
// logged and the reload goes on. Several handlers run in the order registered; a null one is ignored. Not run when the
// game exits (ViceHook unloads nothing then), nor for a module ViceHook did not load itself. Register from DllMain or
// any thread. Since ViceHook 0.10.0 (GetProcAddress for older ones).
VH_API void unloadHandlerRegister(HMODULE module, void (*handler)());
// The .asi files of the last load, in the order they were tried, loaded or not.
VH_API int getPluginCount();
// Plugin INDEX: its file name ("ViceMenu.asi", UTF-8) into NAME, cut to CAP bytes; ERROR gets 0 when it loaded, else
// the Windows error LoadLibrary gave. Returns the name's whole length, or -1 for an INDEX past the end. Any thread.
// The milliseconds of a game frame the plugin at INDEX (as getPluginInfo's) takes: its scripts, keyboard handlers,
// event handlers and menu callbacks, averaged over about a second; MOST (may be null) gets the most in one frame in the
// last 2 s. -1 for one that isn't loaded. One over 5 ms is named once in ViceHook.log. Any thread. Since 0.12.0.
VH_API float getPluginTime(int index, float* most);
// ERROR for a plugin ViceHook switched off after its code faulted three times (its script, a keyboard handler, an event
// handler, a menu callback or a native watcher): its scripts end and its handlers, pages and hooks are gone until the
// next reload. Since ViceHook 0.12.0.
#define VH_PLUGIN_SWITCHED_OFF 0x20564801u
// A plugin's manifest (B33): MyPlugin.manifest.ini beside MyPlugin.asi says what the plugin needs, so a player with an
// older ViceHook or without a tool is told what's missing instead of the plugin failing. Its [plugin] section:
//   min_vicehook = 0.21.0               the oldest ViceHook it runs on
//   exports = textStyleCreate, layerDraw ViceHook exports it calls
//   tools = vicerpf.exe                  programs it runs: found as ViceHook finds vicerpf.exe, else in the mods folder,
//                                        beside ViceHook.dll or on PATH
// A plugin that needs something missing isn't loaded: ViceHook.log and a notification name it and every reason, its
// ERROR is VH_PLUGIN_NEEDS, and getPluginNeeds gives the reason ("needs ViceHook 0.22.0 or newer (this is 0.21.0); it
// needs vicerpf.exe, which isn't here ..."), returning its whole length (0 for a plugin that loaded or failed for
// another reason). install.bat -Doctor checks the same. Newer than 0.20.0.
#define VH_PLUGIN_NEEDS 0x20564802u
VH_API int getPluginNeeds(int index, char* out, int cap);
VH_API int getPluginInfo(int index, char* name, int cap, uint32_t* error);

// Since ViceHook 0.9.1 (GetProcAddress for older ones): this build, such as "0.9.1 release 1a2b3c4": the version,
// "release" when tools/release.ps1 built it ("dev" for any other build) and the commit it was built from (with
// "-dirty" when it had changes not committed). UTF-8 into OUT, cut to CAP bytes; returns the whole length. Any thread.
// "release" only says how it was built: the release page's SHA-256, not this text, proves a file official.
VH_API int getHookBuild(char* out, int cap);
// Zips what a bug report needs into one file next to ViceHook.dll, ViceHook-support-<date>-<time>.zip, and writes its
// path to OUTPATH (UTF-8, CAP bytes; empty when it failed). In it: info.txt (versions, layer, runner, plugins, the
// engine patterns that resolved), mods.txt (each file under the mods folder with its size, date and file version), the
// logs (the last 4 MB of ViceHook.log, 1 MB of each other), the crash report if there is one, and the settings files.
// The Windows user's profile folder is written as %USERPROFILE% in them. Nothing is sent anywhere. FALSE when the zip
// can't be written. Any thread. The console's `bundle` does the same. Newer than 0.20.0.
VH_API BOOL supportBundle(char* outPath, int cap);

// ViceHook's own keys: VH_KEY_CONSOLE (` unless changed) opens the console, VH_KEY_RELOAD (Insert unless changed)
// reloads every plugin. Their presses never reach keyboardHandler. getHookKey: the key's virtual-key code, 0 for none,
// -1 for an unknown `which`. setHookKey: vk 0 takes the key away; saved in ViceHook.ini beside ViceHook.dll ([keys]
// console_key, reload_key), so it holds from the next start's first frame too. FALSE for a mouse or pad button, or the
// other one's key. requestPluginReload: the plugins reload after this frame's scripts (the calling plugin too), as
// pluginsReload does. getHookKey and requestPluginReload: any thread; setHookKey: script thread (a script fiber or a
// keyboard handler; off it FALSE). Since ViceHook 0.9.1 (GetProcAddress for older ones).
#define VH_KEY_CONSOLE 0
#define VH_KEY_RELOAD 1
#define VH_KEY_COUNT 2
VH_API int getHookKey(int which);
VH_API BOOL setHookKey(int which, int vk);
VH_API void requestPluginReload();
// Timings in ViceHook.log every 10 s: the game thread's share (keys and pads, plugins, the end of the frame) and the
// overlay's repaints, as ViceHook.ini [debug] perf_log=1 does from the start. For a plugin's own performance switch.
// Any thread. Since ViceHook 0.9.1 (GetProcAddress for older ones).
VH_API void setPerfLog(BOOL on);
// TRUE while the game is in front (a window of its process is the foreground window), or while another program is in
// front (Discord on a second monitor) but the game is in plain view: nothing of another program covers its picture.
// Pad buttons reach keyboardHandler then too, and the overlay stays on the game; keyboard keys only with the game in
// front. Any thread. Since ViceHook 0.9.1 (GetProcAddress for older ones); the game in plain view counts since
// 0.10.0.
VH_API BOOL gameInView();

// vicerpf mods, since ViceHook 0.13.0 (GetProcAddress for older ones). A vicerpf mod (a folder with vicerpf-mod.json,
// or a zip of one: github.com/0x000NULL/vicerpf) changes the game's own files: textures in its texture stores and
// dictionaries, text labels, map entities and more. ViceHook runs vicerpf.exe for it, which rebuilds the files the mod
// goes into under rpf\ of the mods folder, and puts vicerpf's loader (vicerpf_mods.dll) beside ViceHook.dll the first
// time. The game opens its archives and texture stores at boot, so what a job builds is used from the NEXT START: tell
// the player to restart when a job is VH_RPFMOD_DONE. A rebuild can take from seconds to many minutes and write GBs.
//
// Each call starts a job and returns its id (> 0) at once: one job runs at a time, in the order asked, on a thread of
// ViceHook's own. A job that can't start (no vicerpf.exe, no game folder, no such path) still gets an id, and is
// VH_RPFMOD_FAILED with the reason in its output. Paths are UTF-8, a relative one from ViceHook's folder. While the game
// holds a file a job must replace, vicerpf fails and leaves the mods folder as it was: run the same install from
// install.bat -Mod with the game closed. All six: any thread, not from DllMain.
//
// rpfModInstall: install or upgrade the mod at PATH (vicerpf mod install). rpfModUninstall: remove the installed mod
// NAME (its manifest's name). rpfModList: vicerpf mod list --json, one JSON object per line in the job's output.
#define VH_RPFMOD_UNKNOWN -2  // no such job (or one of the oldest, past the last 256)
#define VH_RPFMOD_FAILED -1
#define VH_RPFMOD_QUEUED 0
#define VH_RPFMOD_RUNNING 1
#define VH_RPFMOD_DONE 2      // built: the game uses it from the next start
VH_API int rpfModInstall(const char* utf8Path);
VH_API int rpfModUninstall(const char* utf8Name);
VH_API int rpfModList();
VH_API int rpfModJobState(int job);
// What vicerpf printed (its last 256 KiB), and ViceHook's own lines, UTF-8 into OUT, cut to CAP bytes; returns the
// whole length, or -1 for an unknown job. Read it again after the job ends for all of it.
VH_API int rpfModJobOutput(int job, char* out, int cap);
// Where ViceHook found vicerpf.exe and the game folder, the mods folder, and whether the loader is in it: four lines,
// UTF-8 into OUT, cut to CAP bytes; returns the whole length. ViceHook.ini [vicerpf] exe= and game= set the first two.
VH_API int rpfModInfo(char* out, int cap);

// ---- Exported by a plugin -------------------------------------------------
// extern "C" __declspec(dllexport) void ViceHookOnLoad();
// Optional. ViceHook calls it once per load, right after it loads the plugin, outside the loader lock: for work the
// plugin's DllMain must not do, such as starting a process. On the first load it runs on ViceHook's start thread, and
// the plugin's script may already be running, on another thread. On a reload (the reload key, the console's `reload`,
// pluginsReload or requestPluginReload) it runs on the script thread at the end of a frame, which waits for it: return
// quickly. No natives in it: they are refused on either thread. A fault in it is caught and logged. Not called for an
// .asi that ViceHook didn't load itself (one the layer or an ASI loader loaded). Since ViceHook 0.9.1; older builds
// never call it.
