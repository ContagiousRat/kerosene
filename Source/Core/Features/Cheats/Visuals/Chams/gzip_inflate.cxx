#include "gzip_inflate.h"

#include <cstring>

namespace cheat {
namespace gzip_inflate {

namespace {

struct bit_reader {
	const std::uint8_t* data;
	std::size_t size;
	std::size_t byte_pos = 0;
	std::uint32_t bit_buf = 0;
	int bit_count = 0;

	bool ensure(int n) {
		while (bit_count < n) {
			if (byte_pos >= size) return false;
			bit_buf |= static_cast<std::uint32_t>(data[byte_pos++]) << bit_count;
			bit_count += 8;
		}
		return true;
	}

	bool get(int n, std::uint32_t& out) {
		if (!ensure(n)) return false;
		out = bit_buf & ((1u << n) - 1u);
		bit_buf >>= n;
		bit_count -= n;
		return true;
	}

	bool align_byte() {
		bit_buf = 0;
		bit_count = 0;
		return true;
	}
};

struct huff {
	std::uint16_t counts[16] = { 0 };
	std::uint16_t symbols[288];
	int symbol_count = 0;
};

bool build_huff(huff& h, const std::uint8_t* lengths, int n) {
	for (int i = 0; i < 16; ++i) h.counts[i] = 0;
	for (int i = 0; i < n; ++i) {
		if (lengths[i] > 15) return false;
		h.counts[lengths[i]]++;
	}
	h.counts[0] = 0;
	std::uint16_t offsets[16] = { 0 };
	std::uint16_t sum = 0;
	for (int i = 1; i < 16; ++i) {
		offsets[i] = sum;
		sum += h.counts[i];
	}
	h.symbol_count = sum;
	for (int i = 0; i < n; ++i) {
		int len = lengths[i];
		if (len > 0)
			h.symbols[offsets[len]++] = static_cast<std::uint16_t>(i);
	}
	return true;
}

bool decode_symbol(bit_reader& r, const huff& h, int& out) {
	int code = 0;
	int first = 0;
	int index = 0;
	for (int len = 1; len <= 15; ++len) {
		std::uint32_t bit = 0;
		if (!r.get(1, bit)) return false;
		code |= static_cast<int>(bit);
		int count = h.counts[len];
		if (code - count < first) {
			out = h.symbols[index + (code - first)];
			return true;
		}
		index += count;
		first += count;
		first <<= 1;
		code <<= 1;
	}
	return false;
}

const int len_base[29] = {
	3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
	35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
const int len_extra[29] = {
	0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
	3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
const int dist_base[30] = {
	1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
	257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
	8193, 12289, 16385, 24577
};
const int dist_extra[30] = {
	0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
	7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

bool inflate_block(bit_reader& r, std::vector<std::uint8_t>& out, const huff& lit, const huff& dist) {
	for (;;) {
		int sym = 0;
		if (!decode_symbol(r, lit, sym)) return false;
		if (sym < 256) {
			out.push_back(static_cast<std::uint8_t>(sym));
		} else if (sym == 256) {
			return true;
		} else {
			sym -= 257;
			if (sym >= 29) return false;
			std::uint32_t extra = 0;
			if (len_extra[sym] > 0 && !r.get(len_extra[sym], extra)) return false;
			int length = len_base[sym] + static_cast<int>(extra);

			int dsym = 0;
			if (!decode_symbol(r, dist, dsym)) return false;
			if (dsym >= 30) return false;
			std::uint32_t dextra = 0;
			if (dist_extra[dsym] > 0 && !r.get(dist_extra[dsym], dextra)) return false;
			int distance = dist_base[dsym] + static_cast<int>(dextra);

			if (distance > static_cast<int>(out.size())) return false;
			std::size_t src = out.size() - static_cast<std::size_t>(distance);
			for (int i = 0; i < length; ++i)
				out.push_back(out[src + i]);
		}
	}
}

bool build_fixed(huff& lit, huff& dist) {
	std::uint8_t lit_len[288];
	for (int i = 0; i <= 143; ++i) lit_len[i] = 8;
	for (int i = 144; i <= 255; ++i) lit_len[i] = 9;
	for (int i = 256; i <= 279; ++i) lit_len[i] = 7;
	for (int i = 280; i <= 287; ++i) lit_len[i] = 8;
	if (!build_huff(lit, lit_len, 288)) return false;
	std::uint8_t dist_len[30];
	for (int i = 0; i < 30; ++i) dist_len[i] = 5;
	return build_huff(dist, dist_len, 30);
}

bool inflate(const std::uint8_t* src, std::size_t src_size, std::vector<std::uint8_t>& out) {
	bit_reader r{ src, src_size, 0, 0, 0 };
	for (;;) {
		std::uint32_t bfinal = 0, btype = 0;
		if (!r.get(1, bfinal)) return false;
		if (!r.get(2, btype)) return false;

		if (btype == 0) {
			r.align_byte();
			if (r.byte_pos + 4 > src_size) return false;
			std::uint16_t len = static_cast<std::uint16_t>(src[r.byte_pos]) |
				(static_cast<std::uint16_t>(src[r.byte_pos + 1]) << 8);
			r.byte_pos += 4;
			if (r.byte_pos + len > src_size) return false;
			out.insert(out.end(), src + r.byte_pos, src + r.byte_pos + len);
			r.byte_pos += len;
		} else if (btype == 1) {
			huff lit, dist;
			if (!build_fixed(lit, dist)) return false;
			if (!inflate_block(r, out, lit, dist)) return false;
		} else if (btype == 2) {
			std::uint32_t hlit = 0, hdist = 0, hclen = 0;
			if (!r.get(5, hlit)) return false;
			if (!r.get(5, hdist)) return false;
			if (!r.get(4, hclen)) return false;
			int nlit = static_cast<int>(hlit) + 257;
			int ndist = static_cast<int>(hdist) + 1;
			int nclen = static_cast<int>(hclen) + 4;
			if (nlit > 286 || ndist > 30) return false;

			static const int order[19] = {
				16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
			};
			std::uint8_t cl_len[19] = { 0 };
			for (int i = 0; i < nclen; ++i) {
				std::uint32_t v = 0;
				if (!r.get(3, v)) return false;
				cl_len[order[i]] = static_cast<std::uint8_t>(v);
			}
			huff cl;
			if (!build_huff(cl, cl_len, 19)) return false;

			std::uint8_t lengths[286 + 30] = { 0 };
			int total = nlit + ndist;
			int i = 0;
			while (i < total) {
				int sym = 0;
				if (!decode_symbol(r, cl, sym)) return false;
				if (sym < 16) {
					lengths[i++] = static_cast<std::uint8_t>(sym);
				} else if (sym == 16) {
					if (i == 0) return false;
					std::uint32_t rep = 0;
					if (!r.get(2, rep)) return false;
					rep += 3;
					if (i + static_cast<int>(rep) > total) return false;
					std::uint8_t prev = lengths[i - 1];
					for (std::uint32_t k = 0; k < rep; ++k) lengths[i++] = prev;
				} else if (sym == 17) {
					std::uint32_t rep = 0;
					if (!r.get(3, rep)) return false;
					rep += 3;
					if (i + static_cast<int>(rep) > total) return false;
					for (std::uint32_t k = 0; k < rep; ++k) lengths[i++] = 0;
				} else if (sym == 18) {
					std::uint32_t rep = 0;
					if (!r.get(7, rep)) return false;
					rep += 11;
					if (i + static_cast<int>(rep) > total) return false;
					for (std::uint32_t k = 0; k < rep; ++k) lengths[i++] = 0;
				} else {
					return false;
				}
			}
			huff lit, dist;
			if (!build_huff(lit, lengths, nlit)) return false;
			if (!build_huff(dist, lengths + nlit, ndist)) return false;
			if (!inflate_block(r, out, lit, dist)) return false;
		} else {
			return false;
		}

		if (bfinal) break;
	}
	return true;
}

} // anonymous namespace

bool is_gzip(const std::vector<std::uint8_t>& data) {
	return data.size() >= 3 &&
	       data[0] == 0x1f && data[1] == 0x8b && data[2] == 0x08;
}

bool decompress(const std::vector<std::uint8_t>& in, std::vector<std::uint8_t>& out) {
	out.clear();
	if (!is_gzip(in)) return false;
	if (in.size() < 10) return false;

	std::size_t pos = 10;
	std::uint8_t flg = in[3];
	if (flg & 0x04) {
		if (pos + 2 > in.size()) return false;
		std::uint16_t xlen = static_cast<std::uint16_t>(in[pos]) |
			(static_cast<std::uint16_t>(in[pos + 1]) << 8);
		pos += 2 + xlen;
		if (pos > in.size()) return false;
	}
	if (flg & 0x08) {
		while (pos < in.size() && in[pos] != 0) ++pos;
		++pos;
	}
	if (flg & 0x10) {
		while (pos < in.size() && in[pos] != 0) ++pos;
		++pos;
	}
	if (flg & 0x02) {
		pos += 2;
	}
	if (pos > in.size()) return false;

	out.reserve(in.size() * 4);
	return inflate(in.data() + pos, in.size() - pos, out);
}

} // namespace gzip_inflate
} // namespace cheat
