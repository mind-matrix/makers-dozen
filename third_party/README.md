# Third-party code

| Library | Version | Licence | Use |
|---|---|---|---|
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | BSD-3-Clause | Unit tests; JunkEngine's copy when it builds one |
| [cgltf](https://github.com/jkuhlmann/cgltf) | JunkEngine's copy | MIT | Reading GLB files back in tests |
| [stb_image](https://github.com/nothings/stb) | 2.34 (6b5799b) | MIT or public domain | Reading the character creator's textures (`runtime/Creator`); JunkEngine's copy when it builds one |
| [xatlas](https://github.com/jpcy/xatlas) | f700c77 | MIT | One texture atlas per character (`tools/Surface`) |

JunkEngine (MIT) is fetched by `cmake/MakersDozenDependencies.cmake` at the commit in `MD_JUNK_ENGINE_GIT_TAG`. The
tools also use the copies of meshoptimizer (MIT), nlohmann/json (MIT), stb_image and stb_image_write (MIT or public
domain) and Jolt Physics (MIT) that JunkEngine builds.
