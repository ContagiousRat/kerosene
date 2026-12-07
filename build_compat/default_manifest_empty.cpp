// Intentionally empty translation unit.
//
// GCC's specs unconditionally add "%:if-exists(default-manifest.o%s)" to the
// startfile set. The MinGW-w64 runtime ships a default-manifest.o whose
// manifest requests "asInvoker" (resource id 1). Linking our own
// requireAdministrator manifest (obj/uac.res, also id 1) then makes ld fail
// with ".rsrc merge failure: multiple non-default manifests".
//
// Building this file as build_compat/default-manifest.o and passing
// -Bbuild_compat/ makes the specs lookup resolve to this blank object, so the
// asInvoker manifest is never linked and obj/uac.res is the only manifest.
