# Vendored: 7-Zip's decoder for .7z files

The parts of the LZMA SDK (7-Zip 26.07, the folder `C` of github.com/ip7z/7zip at c1cca6e5) that open an archive in memory and
unpack LZMA, LZMA2, PPMd and stored files with the usual filters. By Igor Pavlov, who placed them in the public domain, as the
first line of each file says. Nothing in them is changed but the line endings. `src/Archive.cpp` uses them (2.8.0: many
emojis at once).
