# Third-party code

| Library | Version | Licence | Use |
|---|---|---|---|
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | BSD-3-Clause | Unit tests; JunkEngine's copy when it builds one |
| [ggml](https://github.com/ggml-org/ggml) | 1.0.0 (417a024) | MIT | Computing the motion model (`tools/MotionModel`); only with `MD_BUILD_MOTION_MODEL` |
| [cgltf](https://github.com/jkuhlmann/cgltf) | JunkEngine's copy | MIT | Reading GLB files back in tests |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) | 1.3 | MIT | Levels of detail of exported characters (`runtime/Export`) |
| [stb_image, stb_image_write](https://github.com/nothings/stb) | 6b5799b | MIT or public domain | Reading the character creator's textures (`runtime/Creator`) and writing those of exported characters (`runtime/Export`); JunkEngine's copies when it builds them |
| [ufbx](https://github.com/ufbx/ufbx) | 0.23.0 | MIT or public domain | Reading FBX takes (`tools/Motion`) |
| [xatlas](https://github.com/jpcy/xatlas) | f700c77 | MIT | One texture atlas per character (`tools/Surface`) |

The character creator's web build also holds parts of Emscripten 7.0.1 and musl (MIT), LLVM's C++ library and
compiler-rt (Apache-2.0 with LLVM Exceptions), webgpu.h (BSD-3-Clause) and dlmalloc (public domain).
`examples/CharacterCreator/web/licences.txt`, which its page shows, carries the notices of all code in that build; keep
it in step when a library or the toolchain changes.

JunkEngine (AGPL-3.0) is fetched by `cmake/MakersDozenDependencies.cmake` at the commit in `MD_JUNK_ENGINE_GIT_TAG`. Its
copyright holder also licenses the compiled engine inside the released character creator under the MIT License; see
`NOTICE`. The tools also use the copies of meshoptimizer (MIT), nlohmann/json (MIT), stb_image and stb_image_write (MIT
or public domain) and Jolt Physics (MIT) that JunkEngine builds.
