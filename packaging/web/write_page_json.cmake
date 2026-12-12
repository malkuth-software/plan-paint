# Writes the site's page.json from page.json.in (cmake/GUIFormsFrontend.cmake,
# the paint-web-site target), after the program's module is in the site.
# Its version is the release and the first 12 digits of the module's
# SHA-256: the shell appends it to every URL it loads (?v=), so a published
# build is never served from an earlier one's cached files.
#   cmake -DTEMPLATE=<page.json.in> -DSITE=<site> -DRELEASE=<x.y.z> -P write_page_json.cmake
file(SHA256 "${SITE}/plan_paint.wasm" module_digest)
string(SUBSTRING "${module_digest}" 0 12 module_digest)
set(PAINT_WEB_VERSION "${RELEASE}-${module_digest}")
configure_file("${TEMPLATE}" "${SITE}/page.json" @ONLY)
