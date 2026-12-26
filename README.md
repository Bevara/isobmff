# isobmff
This filter reads the files of the ISO base media family: MP4, MOV, 3GP, CMAF fragments and Motion JPEG 2000 (ISO/IEC 14496-12 and derived specifications). It reads the projection, region-wise packing, rotation and stereo layout of 360-degree videos in OMAF (23090-2), and the pictures that OMAF builds from the tiles of other tracks for a viewport. It reads AV2 tracks (av02 and au02), as the AV2 binding of the Alliance for Open Media defines them. Writing MP4 files is the work of mp4mx.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute isobmff_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
