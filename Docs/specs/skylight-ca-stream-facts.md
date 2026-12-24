# SkyLight Core Animation command stream and layer record facts

Clean-room facts from the reference server's notes on QuartzCore 26.7.2 streams. Covers the render-server command table, layer-record colour encoding and IOSurface-backed contents.

## Server command stream (`CA::Render::Server::CmdStreamMsg::run`)

- The command table contains commands `0x0` through `0x28`. Command `0x19` and anything above `0x28` is a fatal error for Apple's render server too. An error "unknown command 0x40" means an earlier command or object was read with the wrong length.
- `set_colorspace` (9) decodes as a descriptor: `i8 kind`, then nothing for kinds 0 and 3; `i8` for kind 1; a CF object (ICC data) for kinds 2 and 4.
- `ImageProvider::set_subimage` (`0x17`): id, three `int32`, an object, two `int32`.
- `GradientLayer`: the cached texture is present when Object flags bit 11 is set; a colorspace always follows.
- `add_animation` (4): layer id and an Animation object. Every animation class is read to its end (`skip_animation`): Basic `0x05`, External `0x11`, Group `0x15`, Keyframe `0x1b`, MatchMove `0x20`, MatchProperty `0x21`, Spring `0x35`, Transition `0x3d`; with Array 1, Function `0x13`, KeyPathValue `0x1c`, and CF types 8 to 13. The server displays model values; nothing is animated. Images carried only by an animation are read in order with the message's out-of-line data.

## Layer record colour fields

Evidence from QuartzCore encoders/property-copy paths (`Render::Layer::encode`, `-[CALayer _copyRenderLayer:...]`, `OGL::render_contents_background`, `Render::Layer::copy_properties`) and captured Finder streams.

- `contentsMultiplyColor` is the `0x14`-byte block at `ext + 0x134` (premultiplied, default white).
- `contentsSwizzle` `"AAAA"` is bit 0 of the last byte of the extension block.
- AppKit tints a template image (black with alpha) using both fields. Contents colour is `texture (swizzled) x Image colour x multiply colour`. A captured stream held the tint of a test symbol `(0.1234, 0.5678, 0.9012, alpha 0.7)` exactly, premultiplied.
- An Image owns its colour: a record referring to the image by id keeps that colour.
- Property groups of a record are selected by the group mask: `0x200` filters, `0x400` background filters, `0x800` compositingFilter, `0x8000` multiply colour and swizzle. A record carrying the bit replaces the values, including replacing them with nothing. A captured appearance change replaces `plusD` with `plusL` this way.

## IOSurface-backed contents (RenderBox: SwiftUI `Canvas`, gradients, `drawingGroup`)

Measured on macOS 26.7.2 with the same program; local and Mac layer trees matched.

- RenderBox's surface layer has position `(0,0)` and bounds `0 x 0` on the Mac as well. Its `contentsGravity` is `bottomLeft`, its `contentsRect` selects a piece of a shared (atlas) surface, and contents are drawn at natural size.
- In the commit, contents are a `Surface` object without a size, and pixels are a port of the surface (`IOSurfaceCreateMachPort`), not a memory entry. The reference CA render stub looks up the id and sends `IOSURFID` + id in place of the memory; its scene reader maps the surface through `/dev/iosurface`.
- `contentsRect` is the vector at index 5 among the extension block's objects; `contentsGravity` is bits 12..15 of the second flag word.
- If a surface is drawn into again without new contents (only a new `contentsRect`), the copy is taken again with every record of a layer that shows it.
- Not handled by the reference: `contentsScale` (treated as 1), non-resize gravities on sized layers, a surface redrawn without any commit.
- The mark is not memory: every path that treats "the next port with data" as pixels of a picture or queue reads through `ool_load_memory`, which skips it. Without that skip the Finder's desktop icons disappeared and Window > Move and Resize failed.

## Remote contexts and WebKit pages

Evidence from the reference's `calayerhost` test and development notes.

- A remote CAContext (`+[CAContext remoteContextWithOptions:]`, no window of the window server) registers like any context (`CASRegisterClient 0x9d0a`; the context id is a random 32-bit number on macOS, a counter in the stub: used only as a key) and commits normally.
- Another process displays it with a `CALayerHost` (layer class `0x1f`: flags, port, `i32` context id, `u8`); the reference scene reader paints the hosted root inside the host layer. A context without a window gets a render window when it commits (the Dock draws this way). The `repaint` path shows the scene again when a `CALayerHost` names it; releasing that window means a remote context is shown only inside its host layer (the first version drew a second copy at the screen origin).
- A `Surface` object (type `0x39` / `0x53`) of mode 1 wraps another Surface: the pixels are the inner surface's (shared memory, or for a GPU-process IOSurface the `IOSURFID` record the CA render stub forwards). macOS 26 WebKit puts its page tiles into layers this way (`RemoteLayerTreeDrawingAreaMac`: the UI process builds layers, the GPU process draws into IOSurfaces); before this the tiles read as a `0 x 0` image and only the background colour showed.
- Debug aid: `CA_DEBUG=1` prints `contents: IOSurface N WxH` per layer; `CA_DUMP=dir` keeps every command stream.
