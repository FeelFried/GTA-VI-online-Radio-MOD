#pragma once
// Logos of the stations of our own on the radio wheel (wheel_stations=1).
//
// Ported from ViceRadio's logo.rs (https://github.com/Ember-ReD/ViceRadio, AGPL-3.0-only, by
// Ember-ReD): the picture becomes a texture pool file the game can load itself (RDS5 / ETPF,
// 256x256 BC3 in the console's tiled layout, zlib), named by a texture hash of the game's kind.

#include <cstddef>
#include <cstdint>
#include <string>

namespace fm {

// The game's 64-bit texture name hash.
uint64_t texture_hash(const void* data, size_t size);
inline uint64_t texture_hash(const std::string& s) { return texture_hash(s.data(), s.size()); }

// Makes (once) the pool file for a picture in `folder` and returns the texture it holds, 0 on
// failure (`error` says why). `pool` gets the pool file's path.
uint64_t wheel_logo_prepare(const std::wstring& picture, const std::wstring& folder, std::wstring& pool,
                            std::string& error);

} // namespace fm
