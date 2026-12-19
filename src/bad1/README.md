# BAD1

An extremely small monochrome frame codec (w/ compression). Made out of boredom and laziness.

## Encode

The encoder consumes concatenated raw 8-bit grayscale frames (no headers):

```sh
bad1_encode 480 360 30 1 6570 frames.gray badapple.bad1
```

To create `frames.gray`, use any offline video conversion tool (ffmpeg PLEASE). That tool is not a runtime dependency. The input must contain exactly `width * height * frame_count` bytes.

## Play

```sh
bad1_sdl3_player badapple.bad1
```

Space pauses/resumes; Escape exits.

## Library API

```cpp
bad1::Decoder decoder("badapple.bad1");
std::vector<uint8_t> grayscale;
decoder.seek(100, grayscale); // random access
// grayscale contains width*height bytes, each 0 or 255
```

## Limitations

Tons. I'll not even be listing them.
