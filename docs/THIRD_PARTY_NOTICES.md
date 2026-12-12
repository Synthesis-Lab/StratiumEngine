# Third-party notices

## nlohmann/json

The Core scene serializer and Editor asset catalog use nlohmann/json v3.12.0,
distributed under the MIT License. The upstream license is available at
https://github.com/nlohmann/json/blob/v3.12.0/LICENSE.MIT.

## toml++

The Editor uses toml++ v3.4.0 for project and user-preference configuration.
It is distributed under the MIT License:
https://github.com/marzer/tomlplusplus/blob/v3.4.0/LICENSE.

## cgltf

The editor uses cgltf v1.14 by Johannes Kuhlmann for glTF 2.0 parsing.
cgltf is distributed under the MIT License:

Copyright (c) 2018-2021 Johannes Kuhlmann

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## SDL_image

The Graphics image decoder uses SDL_image v3.2.4 with its stb_image backend
for JPEG decoding. SDL_image is distributed under the zlib license:
https://github.com/libsdl-org/SDL_image/blob/release-3.2.4/LICENSE.txt.
The bundled stb_image v2.30 component is public domain:
https://github.com/nothings/stb/blob/master/stb_image.h.

## Editor fonts

The Editor bundles the official Inter variable TTF from the Google Fonts
`ofl/inter` distribution and JetBrains Mono Regular from the official
JetBrainsMono repository. Both are distributed under the SIL Open Font
License; copies of the applicable upstream license files are in
`resources/fonts/`.

The Lucide icon TTF is from the official `lucide-static` 0.323.0 package
published by the Lucide project. Lucide is distributed under the ISC License;
the package license also includes the MIT attribution for icons derived from
Feather. The full notice is included as `resources/fonts/Lucide-ISC.txt`.
CMake copies the three font files beside the Editor executable at build time.
