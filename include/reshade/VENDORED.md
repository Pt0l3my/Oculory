# Vendored ReShade add-on API headers

The `*.hpp` files here are unmodified copies of the `include/` headers of ReShade 6.0.0 (tag `v6.0.0` of
https://github.com/crosire/reshade, BSD 3-Clause, see `LICENSE.md`), API version 10. Oculory uses them only in
`src/Reshade.cpp`: registering as an add-on and switching depth-of-field techniques off and on around the frames an NPC's
picture is read from. API version 10 is kept on purpose: a ReShade refuses an add-on built for a newer API than its own,
and these calls have not changed since, so any ReShade 6.0 or later with add-on support takes it.
