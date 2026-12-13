/* ImageIO framework shell: the CGImageSource/CGImageDestination
   implementations live in ravyn's CoreGraphics (Onyx2D-backed), as they did
   before this framework existed.  A binary-compatible client that links
   -framework ImageIO (as on macOS, where ImageIO owns these symbols) gets
   them here through CoreGraphics named as an upward library, the same
   mechanism CoreGraphics uses for SkyLight.  This file defines no CG
   symbols of its own, so there is exactly one implementation. */
int _EdenImageIOFrameworkVersion = 1;
