/**
   @autor    TimiWho
   @version  1.0
   @created  26.11.2026
   @updated  26.11.2026 | HW51-Type-1-Rahmen und begrenzte Protobuf-Auswertung
   Protokollreferenz: rabits/ha-ef-ble 4c410ec, packet.py / wn511_sys.proto.
   TX-Freigabe: Anmeldung, Status, Protokoll-ACK und ausdrueckliche Moduswahl.
*/
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>

namespace ps {
constexpr size_t MAX_PAYLOAD = 2048;
struct Packet {
  uint8_t version = 3, src = 0x21, dst = 0x35, dsrc = 1, ddst = 1;
  uint8_t cmdSet = 0x35, cmdId = 0x89;
  std::vector<uint8_t> payload;
};
struct Heartbeat {
  uint64_t field[64] = {};
  bool present[64] = {};
};
struct SystemHeartbeat {
  static constexpr uint32_t missing = UINT32_MAX;
  uint32_t upperLimit = missing, lowerLimit = missing;
  uint32_t permanentWatts = missing, dynamicWatts = missing;
  float displaySoc = -1, lcdSoc = -1;
  bool hasValues() const {
    return upperLimit != missing || lowerLimit != missing || permanentWatts != missing
        || dynamicWatts != missing || displaySoc >= 0 || lcdSoc >= 0;
  }
};
inline uint8_t crc8(const uint8_t* p, size_t n) {
  uint8_t c = 0;
  while (n--) { c ^= *p++; for (unsigned b=0;b<8;++b) c = c & 0x80 ? uint8_t((c<<1)^0x07) : uint8_t(c<<1); }
  return c;
}
inline uint16_t crc16(const uint8_t* p, size_t n) {
  uint16_t c = 0;
  while (n--) { c ^= *p++; for (unsigned b=0;b<8;++b) c = c & 1 ? uint16_t((c>>1)^0xA001) : uint16_t(c>>1); }
  return c;
}
inline bool headerValid(const uint8_t* p, size_t n) {
  return n >= 5 && p[0] == 0xAA && (p[1] == 2 || p[1] == 3 || p[1] == 0x13)
      && crc8(p,4) == p[4] && (size_t(p[2]) + (size_t(p[3])<<8)) <= MAX_PAYLOAD;
}
inline size_t frameSize(const uint8_t* p, size_t n) {
  if (!headerValid(p,n)) return 0;
  const size_t body = size_t(p[2]) + (size_t(p[3])<<8) + ((p[1]&15) == 2 ? 13 : 15);
  return 5 + ((body+15)/16)*16;
}
inline size_t sentinelFrameSize(const uint8_t* p, size_t n) {
  if (!headerValid(p,n) || p[1] != 0x13) return 0;
  const size_t body = size_t(p[2]) + (size_t(p[3])<<8) + 13;
  return 5 + ((body+15)/16)*16;
}
inline bool varint(const uint8_t* p, size_t n, size_t& at, uint64_t& value) {
  value = 0;
  for (unsigned i=0;i<10;++i) {
    if (at >= n) return false;
    const uint8_t b = p[at++];
    if (i == 9 && b > 1) return false; // keine Verschiebung / kein Ueberlauf jenseits uint64
    value |= uint64_t(b & 0x7F) << (i*7);
    if (!(b & 0x80)) return true;
  }
  return false;
}
inline void appendVarint(std::vector<uint8_t>& p, uint32_t value) {
  do { const uint8_t b = value & 0x7F; value >>= 7; p.push_back(value ? b|0x80 : b); } while (value);
}
template <typename Visit>
inline bool walkProto(const uint8_t* p, size_t n, Visit visit) {
  if (n > MAX_PAYLOAD) return false;
  size_t at = 0;
  while (at < n) {
    uint64_t tag;
    if (!varint(p,n,at,tag) || tag < 8 || (tag>>3) > 0x1FFFFFFF) return false;
    const uint32_t field = uint32_t(tag>>3);
    const uint8_t wire = tag & 7;
    uint64_t value = 0;
    size_t skip = 0;
    if (wire == 0) {
      if (!varint(p,n,at,value)) return false;
    } else if (wire == 1) skip = 8;
    else if (wire == 5) skip = 4;
    else if (wire == 2) {
      if (!varint(p,n,at,value) || value > n-at) return false;
      skip = size_t(value);
    } else return false;
    if (skip > n-at) return false;
    if (!visit(field, wire, value, p+at, skip)) return false;
    at += skip;
  }
  return true;
}
inline bool decodeProto(const uint8_t* p, size_t n, Heartbeat& result) {
  Heartbeat next;
  if (!walkProto(p, n, [&](uint32_t field, uint8_t wire, uint64_t value, const uint8_t*, size_t) {
    if (wire == 0 && field < 64) { next.field[field] = value; next.present[field] = true; }
    return true;
  })) return false;
  result = next; // erst nach vollstaendiger Pruefung uebernehmen
  return true;
}
inline bool decodeSystemHeartbeat(const uint8_t* p, size_t n, SystemHeartbeat& result) {
  SystemHeartbeat next;
  if (!walkProto(p, n, [&](uint32_t field, uint8_t wire, uint64_t value, const uint8_t* data, size_t size) {
    if (wire == 0 && value < SystemHeartbeat::missing) {
      if (field == 7 && value <= 100) next.upperLimit = value;
      if (field == 8 && value <= 100) next.lowerLimit = value;
      if (field == 12) next.permanentWatts = value;
      if (field == 13) next.dynamicWatts = value;
    }
    if (field != 65 || wire != 2) return true;
    return walkProto(data, size, [&](uint32_t field, uint8_t wire, uint64_t, const uint8_t* bytes, size_t) {
      if (wire != 5 || (field != 25 && field != 43)) return true;
      const uint32_t bits = uint32_t(bytes[0]) | uint32_t(bytes[1])<<8
          | uint32_t(bytes[2])<<16 | uint32_t(bytes[3])<<24;
      float soc;
      static_assert(sizeof(soc) == sizeof(bits), "Protobuf float requires 32 bits");
      std::memcpy(&soc, &bits, sizeof(soc));
      if (soc >= 0 && soc <= 100) {
        if (field == 25) next.displaySoc = soc;
        else next.lcdSoc = soc;
      }
      return true;
    });
  })) return false;
  result = next;
  return true;
}
inline int64_t signed32(uint64_t value) {
  const uint32_t bits = uint32_t(value);
  return bits & 0x80000000u ? int64_t(bits)-0x100000000LL : int64_t(bits);
}
inline std::vector<uint8_t> encodePlain(const Packet& p) {
  if (p.payload.size() > MAX_PAYLOAD || (p.version != 2 && p.version != 3 && p.version != 0x13)) return {};
  std::vector<uint8_t> out = {0xAA,p.version,uint8_t(p.payload.size()),uint8_t(p.payload.size()>>8),0,0x0D,0,0,0,0,0,0,p.src,p.dst};
  out[4] = crc8(out.data(),4);
  if ((p.version&15) == 3) { out.push_back(p.dsrc); out.push_back(p.ddst); }
  out.push_back(p.cmdSet); out.push_back(p.cmdId);
  out.insert(out.end(),p.payload.begin(),p.payload.end());
  const uint16_t crc = crc16(out.data(),out.size());
  out.push_back(uint8_t(crc)); out.push_back(uint8_t(crc>>8));
  return out;
}
inline bool decodePlain(const uint8_t* p, size_t n, Packet& result) {
  if (!headerValid(p,n)) return false;
  const size_t start = (p[1]&15) == 2 ? 16 : 18;
  const size_t length = size_t(p[2]) + (size_t(p[3])<<8);
  if (n < start+length) return false;
  Packet next;
  next.version=p[1]; next.src=p[12]; next.dst=p[13];
  if (start == 18) { next.dsrc=p[14]; next.ddst=p[15]; }
  else { next.dsrc=0; next.ddst=0; }
  next.cmdSet=p[start-2]; next.cmdId=p[start-1];
  next.payload.assign(p+start,p+start+length);
  // HW51-Nutzdaten sind mit seq[0] XOR-verknuepft, nicht die AEAD-/AES-Schluessel.
  if (p[6]) for (auto& b : next.payload) b ^= p[6];
  const bool sentinel = p[1] == 0x13 && length >= 2
      && next.payload[length-2] == 0xBB && next.payload[length-1] == 0xBB;
  if (!sentinel) {
    if (n < start+length+2) return false;
    const uint16_t expected = uint16_t(p[start+length]) | (uint16_t(p[start+length+1])<<8);
    if (crc16(p,start+length) != expected) return false;
  }
  if (sentinel) next.payload.resize(length-2);
  result = next;
  return true;
}
inline bool permittedTx(const Packet& p) {
  if (p.src != 0x21 || p.dst != 0x35) return false;
  if (p.cmdSet == 0x35 && (p.version == 2 || p.version == 3)) {
    if (p.cmdId == 0x89) return p.payload.empty();
    if (p.cmdId == 0x86 && p.payload.size() == 32) {
      for (const auto b : p.payload) if (!((b>='0'&&b<='9') || (b>='A'&&b<='F'))) return false;
      return true;
    }
  }
  if (p.version == 0x13 && p.cmdSet == 0x14 && p.cmdId == 0x88 && p.dsrc == 0 && p.ddst == 0) {
    size_t at = 1; uint64_t seq;
    return !p.payload.empty() && p.payload[0] == 0x08 && varint(p.payload.data(),p.payload.size(),at,seq)
        && at == p.payload.size() && seq <= 0xFFFFFFFFu;
  }
  if (p.version == 0x13 && p.cmdSet == 0x14 && p.cmdId == 0x82 && p.dsrc == 0 && p.ddst == 0) {
    return p.payload.size() == 2 && p.payload[0] == 0x08 && p.payload[1] <= 1;
  }
  return false; // Leistungs-Sollwert und andere Schreibbefehle bleiben gesperrt.
}
} // namespace ps
