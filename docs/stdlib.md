# Standard library

Standard modules are namespaces under `std`, implemented in `lib/std`. Import a module with `import std.<name>;`; call its items qualified (`std::math::max`) or bring them into scope with `using std::<name>;`.

Contracts listed here are checked by the verifier. Callers must satisfy every `requires`; `ensures` may be assumed after the call. `print` and `println` are compiler built-ins and are not part of `std`.

## `std::io`

```sven
import std.io;
```

- `extern i32 getchar();` and `extern i32 putchar(i32 code);` declare the C stdio functions.
- `void print_char(u8 code)` writes `code` as a byte through `putchar`.
- `bool read_i64(i64& out) diverges` reads a signed decimal integer from standard input. It skips ASCII whitespace (`' '`, `'\t'`, `'\n'`, `'\r'`), accepts an optional `-`, and reads digits until a non-digit. It returns `false` on end of input, a non-digit, or overflow, leaving `out` unchanged; on success it stores the value in `out` and returns `true`. `diverges` marks that reading input may block.

## `std::math`

All functions use `i64`.

| Function | Contract |
| --- | --- |
| `i64 min(i64 lhs, i64 rhs)` | Result is `<= lhs` and `<= rhs`, and equals one of them. |
| `i64 max(i64 lhs, i64 rhs)` | Result is `>= lhs` and `>= rhs`, and equals one of them. |
| `i64 abs(i64 value)` | Requires `value > -9223372036854775808`. Result is `>= 0` and equals `value` or `-value`. |
| `i64 clamp(i64 value, i64 low, i64 high)` | Requires `low <= high`. Result lies in `[low, high]`. |
| `i64 gcd(i64 lhs, i64 rhs)` | Requires `lhs >= 0 && rhs >= 0`. Result is `>= 0`. Uses Euclid's algorithm with `decreases(second)`; `gcd(0, 0)` returns `0`. |

## `std::slice`

Generic helpers over slices. Array arguments are accepted where slice parameters are expected. Functions using ordering require `T` to support the operators they use (`==`, `!=`, `<`, `<=`, `>`).

- `void fill<T>(T[] values, T value)` sets every element to `value`.
- `void copy<T>(const T[] source, T[] target)` requires equal lengths and copies element by element.
- `void reverse_copy<T>(const T[] source, T[] target)` requires equal lengths and copies `source` in reverse order.
- `bool equals<T>(const T[] lhs, const T[] rhs)` is true exactly when lengths and all elements match.
- `i64 index_of<T>(const T[] values, T wanted)` returns the first matching index, or `-1`. If found, no earlier element matches; if not found, no element matches.
- `i64 min_index<T>(const T[] values)` and `i64 max_index<T>(const T[] values)` require `values.len > 0`. They return an index with a minimum or maximum element respectively.
- `i64 sum(const i64[] values)` requires `values.len <= 1000000` and every element in `[-1000000000000, 1000000000000]`. The result stays within `±1000000000000 * values.len` (no overflow).
- `bool is_sorted<T>(const T[] values)` is true when every earlier element is `<=` every later element; false implies an adjacent inversion exists.
- `void gap_pass<T>(T[] values, i64 gap)` requires `0 < gap && gap < values.len`. It is the Shell-sort gap helper and has no `ensures`.
- `void sort<T>(T[] values)` sorts in nondecreasing order (`values[i] <= values[j]` for all `i <= j`). It is Shell sort followed by an insertion-sort pass.
- `i64 lower_bound<T>(const T[] sorted, T wanted)` requires `sorted` to be sorted. It returns a position in `[0, sorted.len]`; all earlier elements are `< wanted`, all elements from the result onward are `>= wanted`.
- `i64 binary_search<T>(const T[] sorted, T wanted)` requires `sorted` to be sorted. It returns an index of `wanted`, or `-1` when no element equals it.

## `std::bytes`

Byte-order readers and writers plus hexadecimal encoding. All functions work on slices and allocate nothing; read/write functions require the offset to leave enough bytes in the slice. The opposite-endian writer/reader functions are direct counterparts.

| Function | Contract and behavior |
| --- | --- |
| `bool is_hex_digit(u8 value)` | True exactly for ASCII `'0'..'9'`, `'a'..'f'`, and `'A'..'F'`. |
| `u8 hex_digit(u8 value)` | Requires `value < 16`. Returns the lowercase hexadecimal digit for `value`. |
| `u8 hex_value(u8 value)` | Requires a valid hexadecimal digit. Returns its numeric value in `[0, 15]`; upper- and lowercase digits are accepted. |
| `u16 read_u16_be(const u8[] data, i64 offset)` / `read_u16_le` | Requires `0 <= offset && offset <= data.len - 2`. Reads a big- or little-endian 16-bit value. |
| `u32 read_u32_be(const u8[] data, i64 offset)` / `read_u32_le` | Requires `0 <= offset && offset <= data.len - 4`. Reads a 32-bit value. |
| `u64 read_u64_be(const u8[] data, i64 offset)` / `read_u64_le` | Requires `0 <= offset && offset <= data.len - 8`. Reads a 64-bit value. |
| `void write_u16_be(u8[] out, i64 offset, u16 value)` / `write_u16_le` | Requires `0 <= offset && offset <= out.len - 2`. Writes the two bytes in the selected order; other bytes are untouched. |
| `void write_u32_be(u8[] out, i64 offset, u32 value)` / `write_u32_le` | Requires `0 <= offset && offset <= out.len - 4`. Writes the four bytes; other bytes are untouched. |
| `void write_u64_be(u8[] out, i64 offset, u64 value)` / `write_u64_le` | Requires `0 <= offset && offset <= out.len - 8`. Writes the eight bytes; other bytes are untouched. |
| `void hex_encode(const u8[] data, u8[] out)` | Requires `data.len <= MAX_HEX_BYTES` and `out.len == data.len * 2`, where `MAX_HEX_BYTES = 4611686018427387903`. Writes each byte as two lowercase hexadecimal digits. |
| `bool hex_decode(const u8[] text, u8[] out)` | Requires `out.len <= MAX_HEX_BYTES` and `text.len == out.len * 2`. Returns `false` without modifying `out` if any character is not a hexadecimal digit; otherwise decodes all pairs and returns `true`. Upper- and lowercase digits are accepted. |

## `std::time`

Proleptic Gregorian calendar and Unix timestamp arithmetic in UTC-style seconds. The module is pure: it has no system-clock source, timezone support, or leap seconds. Supported years are `MIN_YEAR = -9999` through `MAX_YEAR = 9999`; supported day offsets from 1970-01-01 are `MIN_DAY = -4371587` through `MAX_DAY = 2932896`; supported timestamps are `MIN_TIMESTAMP = -377705116800` through `MAX_TIMESTAMP = 253402300799`.

```sven
import std.time;
```

`SECONDS_PER_MINUTE = 60`, `SECONDS_PER_HOUR = 3600`, `SECONDS_PER_DAY = 86400`, and `DAYS_PER_WEEK = 7` are provided as constants.

| Function | Contract and behavior |
| --- | --- |
| `bool is_leap_year(i64 year)` | True exactly for Gregorian leap years (divisible by 4, except centuries not divisible by 400). |
| `bool valid_date(i64 year, i64 month, i64 day)` | True exactly when the year is in `[MIN_YEAR, MAX_YEAR]`, the month is in `[1, 12]`, and the day exists in that month. |
| `i64 days_in_month(i64 year, i64 month)` | Requires a supported year and month `1..12`. Returns `28`–`31` for that month. |
| `i64 days_in_year(i64 year)` | Returns `365` or `366`. |
| `i64 days_from_civil(i64 year, i64 month, i64 day)` | Requires a valid supported date. Returns the day offset from 1970-01-01 in `[MIN_DAY, MAX_DAY]`. |
| `void civil_from_days(i64 days, i64& year, i64& month, i64& day)` | Requires `days` in `[MIN_DAY, MAX_DAY]`. Stores the corresponding supported date: `year` in `[MIN_YEAR, MAX_YEAR]`, `month` in `[1, 12]`, `day` in `[1, 31]`. |
| `i64 weekday_from_days(i64 days)` | Returns the weekday of a day offset as `0` = Monday through `6` = Sunday. |
| `i64 weekday(i64 year, i64 month, i64 day)` | Requires a valid supported date. Returns `0` = Monday through `6` = Sunday. |
| `i64 day_of_year(i64 year, i64 month, i64 day)` | Requires a valid supported date. Returns the 1-based day of the year in `[1, 366]`. |
| `i64 unix_from_civil(i64 year, i64 month, i64 day, i64 hour, i64 minute, i64 second)` | Requires a valid supported date, `0 <= hour <= 23`, `0 <= minute <= 59`, and `0 <= second <= 59`. Returns Unix seconds in `[MIN_TIMESTAMP, MAX_TIMESTAMP]`. |
| `void civil_from_unix(i64 timestamp, i64& year, i64& month, i64& day, i64& hour, i64& minute, i64& second)` | Requires a timestamp in `[MIN_TIMESTAMP, MAX_TIMESTAMP]`. Stores the UTC-style date and time; hours are `0..23`, minutes and seconds are `0..59`. Negative timestamps are rounded down to whole days before splitting the time of day. |
| `bool parse_date(str text, i64& year, i64& month, i64& day)` | Parses exactly `YYYY-MM-DD` with four ASCII year digits in `0000..9999`, two digits each for month and day, and a valid calendar date. Returns `false` and leaves all three outputs unchanged on any mismatch or invalid date; on success stores the parsed date and returns `true`. |
| `void format_date(i64 year, i64 month, i64 day, u8[] out)` | Requires a valid date in `0000..9999` and `out.len >= 10`. Writes zero-padded `YYYY-MM-DD` into `out[0..10]`; bytes from index 10 onward are untouched. |

## `std::text`

Functions over `str` values. A `str` is a byte view: `text.len` is the byte length and `text[i]` is a `u8`. Trim functions return slices of the original string without allocating or modifying bytes. Byte comparisons use unsigned values; `compare` is lexicographic and returns `-1`, `0`, or `1`.

- `bool equals(str lhs, str rhs)` compares length and all bytes.
- `i64 find(str text, u8 wanted)` returns the first index of `wanted`, or `-1`.
- `i64 find_text(str text, str needle)` returns the first index where `needle` occurs, or `-1`. An empty needle returns `0`.
- `bool contains(str text, str needle)` reports whether `find_text(text, needle) >= 0`.
- `bool is_empty(str text)` is true when `text.len == 0`.
- `bool starts_with(str text, str prefix)` and `bool ends_with(str text, str suffix)` test the corresponding byte prefix or suffix.
- `bool is_space(u8 value)` matches `' '`, `'\t'`, `'\n'`, or `'\r'`.
- `bool is_digit(u8 value)` matches ASCII `'0'..'9'`.
- `bool is_alpha(u8 value)` matches ASCII `'a'..'z'` and `'A'..'Z'`.
- `bool is_alphanumeric(u8 value)` matches ASCII digits and letters.
- `bool parse_i64(str text, i64& out)` parses an optional `+` or `-` followed by one or more ASCII digits. No surrounding whitespace is allowed. On failure (empty input, sign only, trailing characters, overflow) it returns `false` and leaves `out` unchanged; on success it stores the value and returns `true`. Both `i64` limits are accepted.
- `bool parse_u64(str text, u64& out)` parses ASCII digits only, with no sign and no whitespace. It accepts the full `u64` range, returns `false` on invalid or overflowing input, and leaves `out` unchanged on failure.
- `str trim_left(str text)`, `str trim_right(str text)`, and `str trim(str text)` remove leading, trailing, or both runs of ASCII whitespace (`is_space`) and return a `str` sharing the original bytes.

## `std::string`

```sven
import std.string;
using std::string;

String text = String::from("hello");
delete text.data;
```

`const i64 MAX_CAPACITY = 1000000;`

`struct String` owns its buffer:

- Fields: `own u8[] data; i64 length;`
- Invariants: `0 <= length && length <= data.len` and `data.len <= MAX_CAPACITY`.
- The caller owns `data`; free it with `delete value.data` when done.

| Member | Contract and behavior |
| --- | --- |
| `static String create(i64 capacity)` | Requires `0 <= capacity <= MAX_CAPACITY`. Returns an empty string whose `data.len == capacity`, with zeroed bytes. |
| `static String from(str text)` | Requires `text.len <= MAX_CAPACITY`. Copies all bytes; result length equals `text.len` and bytes match. An empty input allocates capacity `1`. |
| `i64 len() const` | Returns `length`. |
| `bool empty() const` | Returns `length == 0`. |
| `u8 at(i64 index) const` | Requires `0 <= index && index < length`. Returns `data[index]`. |
| `bool equals(str text) const` | True exactly when length and all bytes match `text`. |
| `void clear()` | Sets `length` to `0`; capacity and stored bytes are kept. |
| `void reserve(i64 capacity)` | Requires `0 <= capacity <= MAX_CAPACITY`. Ensures `data.len >= capacity`, never shrinks (`data.len >= old(data.len)`), and preserves length and existing bytes. No-op when capacity is already sufficient. |
| `bool push(u8 byte)` | Appends one byte and returns `true`, or returns `false` without changes when `length == MAX_CAPACITY`. Grows the buffer when full (doubles capacity, capped at `MAX_CAPACITY`). |
| `bool append(str text)` | Requires `text.len <= MAX_CAPACITY`. Returns `false` without changes when `length + text.len > MAX_CAPACITY`; otherwise appends all bytes and returns `true`. |
| `void copy_to(u8[] out) const` | Requires `out.len >= length`. Copies `data[0..length]` into `out`; bytes after `length` are untouched. |
