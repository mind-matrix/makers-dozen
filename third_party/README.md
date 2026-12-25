# Third-party code

| Library | Version | Licence | Use |
|---|---|---|---|
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | BSD-3-Clause | Unit tests; JunkEngine's copy when it builds one |
| [ggml](https://github.com/ggml-org/ggml) | 1.0.0 (417a024) | MIT | Computing the motion model (`tools/MotionModel`); only with `MD_BUILD_MOTION_MODEL` |
| [cgltf](https://github.com/jkuhlmann/cgltf) | JunkEngine's copy | MIT | Reading GLB files back in tests |
| [stb_image, stb_image_write](https://github.com/nothings/stb) | 6b5799b | MIT or public domain | Reading the character creator's textures (`runtime/Creator`) and writing those of exported characters (`runtime/Export`); JunkEngine's copies when it builds them |
| [ufbx](https://github.com/ufbx/ufbx) | 0.23.0 | MIT or public domain | Reading FBX takes (`tools/Motion`) |
| [xatlas](https://github.com/jpcy/xatlas) | f700c77 | MIT | One texture atlas per character (`tools/Surface`) |

JunkEngine (MIT) is fetched by `cmake/MakersDozenDependencies.cmake` at the commit in `MD_JUNK_ENGINE_GIT_TAG`. The
tools also use the copies of meshoptimizer (MIT), nlohmann/json (MIT), stb_image and stb_image_write (MIT or public
domain) and Jolt Physics (MIT) that JunkEngine builds.
