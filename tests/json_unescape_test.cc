/*
 * This file is part of the Simutrans project under the Artistic License.
 * (see LICENSE.txt)
 */

// Checks utils/json_unescape.h, which the MCP server uses to read JSON strings.

#include "utils/json_unescape.h"

#include <cstdio>
#include <string>

static int failures = 0;

// input: contents of the JSON literal, without the surrounding quotes
static void expect(const std::string &input, const std::string &wanted, const char *what)
{
	const std::string result = json_unescape_string("\"" + input + "\"");
	if(  result != wanted  ) {
		printf("FAIL: %s (%s): got %u bytes:", what, input.c_str(), (unsigned)result.size());
		for(  unsigned char c : result  ) {
			printf(" %02X", c);
		}
		printf("\n");
		failures++;
	}
}

int main()
{
	// unchanged behaviour
	expect("", "", "empty");
	expect("world.get_time()", "world.get_time()", "plain ASCII");
	expect("a\\\"b\\\\c\\/d\\ne\\rf\\tg", "a\"b\\c/d\ne\rf\tg", "simple escapes");
	expect("\xE6\x97\xA5\xE6\x9C\xAC", "\xE6\x97\xA5\xE6\x9C\xAC", "raw UTF-8");
	expect("a\\\\u65e5", "a\\u65e5", "escaped backslash before u");
	expect("\\x", "x", "unknown escape");

	expect("\\b\\f", "\b\f", "backspace and form feed");

	// \uXXXX
	expect("\\u0041", "A", "ASCII as \\u");
	expect("\\u00e9", "\xC3\xA9", "two bytes");
	expect("\\u007f\\u0080", "\x7F\xC2\x80", "one/two byte border");
	expect("\\u07ff\\u0800", "\xDF\xBF\xE0\xA0\x80", "two/three byte border");
	expect("\\u65e5\\u672C\\u8a9e", "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E", "Japanese, both hex cases");
	expect("x\\uffffy", "x\xEF\xBF\xBFy", "last BMP code point");
	expect("\\ud842\\udfb7", "\xF0\xA0\xAE\xB7", "surrogate pair U+20BB7");
	expect("\\uD800\\uDC00", "\xF0\x90\x80\x80", "lowest pair");
	expect("\\uDBFF\\uDFFF", "\xF4\x8F\xBF\xBF", "highest pair");

	// lone surrogates and NUL become U+FFFD
	expect("\\ud842", "\xEF\xBF\xBD", "high surrogate at end");
	expect("\\udfb7a", "\xEF\xBF\xBD" "a", "low surrogate alone");
	expect("\\ud842\\u0041", "\xEF\xBF\xBD" "A", "high surrogate then BMP");
	expect("\\ud842\\ud842\\udfb7", "\xEF\xBF\xBD\xF0\xA0\xAE\xB7", "high surrogate then pair");
	expect("\\ud842\\n", "\xEF\xBF\xBD\n", "high surrogate then other escape");
	expect("a\\u0000b", "a\xEF\xBF\xBD" "b", "NUL");

	// malformed \u stays as before
	expect("\\u", "u", "no digits");
	expect("\\u12", "u12", "too few digits");
	expect("\\u12g4", "u12g4", "not hex");
	expect("\\ud842\\u12", "\xEF\xBF\xBD" "u12", "high surrogate then short escape");

	// borders of the surrogate handling
	expect("a\\", "a\\", "backslash right before the closing quote");
	expect("\\ud842\\ue000", "\xEF\xBF\xBD\xEE\x80\x80", "high surrogate then above the low range");
	expect("\\udc00\\udc00", "\xEF\xBF\xBD\xEF\xBF\xBD", "two low surrogates");
	expect("\\ud842\\xdc00", "\xEF\xBF\xBD" "xdc00", "high surrogate then other escape letter");
	expect("\\ud842xudc00", "\xEF\xBF\xBD" "xudc00", "high surrogate then no backslash");
	expect("\\ud7ff\\ue000", "\xED\x9F\xBF\xEE\x80\x80", "neighbours of the surrogate range");

	if(  failures  ) {
		printf("%d failures\n", failures);
		return 1;
	}
	printf("OK\n");
	return 0;
}
