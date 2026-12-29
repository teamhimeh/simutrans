/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

#ifndef UTILS_JSON_UNESCAPE_H
#define UTILS_JSON_UNESCAPE_H


#include <stddef.h>
#include <string>


/// Reads the four hex digits of a \\uXXXX escape at raw[pos] before raw[end]; false if there are none.
inline bool json_read_hex4(const std::string &raw, size_t pos, size_t end, unsigned long &value)
{
	if (pos + 4 > end) {
		return false;
	}
	value = 0;
	for (size_t i = pos; i < pos + 4; ++i) {
		const char c = raw[i];
		value <<= 4;
		if      (c >= '0' && c <= '9') value |= c - '0';
		else if (c >= 'a' && c <= 'f') value |= c - 'a' + 10;
		else if (c >= 'A' && c <= 'F') value |= c - 'A' + 10;
		else return false;
	}
	return true;
}


/// Appends a code point (at most 0x10FFFF) as UTF-8.
inline void json_append_utf8(std::string &out, unsigned long cp)
{
	if (cp < 0x80) {
		out += (char)cp;
		return;
	}
	if (cp < 0x800) {
		out += (char)(0xC0 | (cp >> 6));
	}
	else {
		if (cp < 0x10000) {
			out += (char)(0xE0 | (cp >> 12));
		}
		else {
			out += (char)(0xF0 | (cp >> 18));
			out += (char)(0x80 | ((cp >> 12) & 0x3F));
		}
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
	}
	out += (char)(0x80 | (cp & 0x3F));
}


/**
 * Resolves the escape sequences of a JSON string literal into UTF-8.
 * Lone surrogates and \\u0000 (which would cut off C strings) become U+FFFD.
 * Of an unknown or malformed escape only the backslash is dropped.
 * @param raw the literal including its surrounding quotes
 */
inline std::string json_unescape_string(const std::string &raw)
{
	std::string out;
	if (raw.size() < 2) {
		return out;
	}
	out.reserve(raw.size());
	const size_t end = raw.size() - 1; // position of the closing quote
	for (size_t i = 1; i < end; ++i) {
		if (raw[i] != '\\' || i + 1 >= end) {
			out += raw[i];
			continue;
		}
		++i;
		switch (raw[i]) {
			case '"':  out += '"';  break;
			case '\\': out += '\\'; break;
			case '/':  out += '/';  break;
			case 'b':  out += '\b'; break;
			case 'f':  out += '\f'; break;
			case 'n':  out += '\n'; break;
			case 'r':  out += '\r'; break;
			case 't':  out += '\t'; break;
			case 'u': {
				unsigned long cp;
				if (!json_read_hex4(raw, i + 1, end, cp)) {
					out += 'u';
					break;
				}
				i += 4;
				if (cp >= 0xD800 && cp <= 0xDBFF) {
					// high surrogate: needs a directly following \\uDC00..\\uDFFF
					unsigned long low;
					if (i + 2 < end && raw[i + 1] == '\\' && raw[i + 2] == 'u'
					    && json_read_hex4(raw, i + 3, end, low) && low >= 0xDC00 && low <= 0xDFFF) {
						cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
						i += 6;
					}
				}
				if (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF)) {
					cp = 0xFFFD;
				}
				json_append_utf8(out, cp);
				break;
			}
			default:   out += raw[i]; break;
		}
	}
	return out;
}

#endif
