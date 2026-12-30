# page

The parts of [Blood Browser](https://github.com/context-dot-dev/blood-browser)
that lay out and draw a web page, for Venule's Preview. They come from its
commit 321052fe40ef2566a58e380ed83c52009b7f9f73, under its MIT licence in
LICENSE, with these changes:

- Only the packages base, dom, css, layout, fonts, raster, paint, unorm and
  avif are here, and html as markup, since Blood has a package of that name.
  Scripts, the network, tabs and the rest of the browser aren't.
- Their tests and test files are left out.
- webfaces holds the code of the browser's engine that reads `@font-face` and
  `@import` rules, from pkg/engine/web/loader_faces.blood and
  loader_scan.blood, with its types made public.
- They build with Blood 0.0.27: `blood rewrite --to 0.0.27`, `.to_owned()` left
  out where a number or a bool is read from a map, and the fields `parent` and
  `props` of `css.Resolved` made public, as paint reads them.

To take a newer version, copy the same packages again and make the same
changes.
