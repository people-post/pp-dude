# Product naming — keep in sync with src/foundation/product/ProductBranding.h.
set(PP_BROWSER_PRODUCT_NAME "PP" CACHE STRING "User-visible product name (kProductName)")
set(PP_BROWSER_PRODUCT_SLUG "pp-browser" CACHE STRING "Runtime identity slug: log files, crash reports, signing (kProductSlug)")
set(PP_BROWSER_DIST_NAME "pp-dude" CACHE STRING "Executable, CPack package and artifact file name (not kProductSlug)")
# Linux has no released install to migrate; elsewhere the folder holds users' data and keeps the old name.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(PP_APP_DIR_NAME_DEFAULT "${PP_BROWSER_DIST_NAME}")
else()
  set(PP_APP_DIR_NAME_DEFAULT "${PP_BROWSER_PRODUCT_SLUG}")
endif()
set(PP_APP_DIR_NAME "${PP_APP_DIR_NAME_DEFAULT}" CACHE STRING
    "Per-user config/data folder and Linux share/<name>/assets (kProductDirName)")
