/*
 * Display escaping follows args_escape and utf8_strvis in arguments.c and utf8.c
 * at tmux 3.7 revision 81f88f8517c9fc5371b56cf117530c6b477c96ac.
 * Window naming and hook inspection share these argument and byte-display rules.
 *
 * Copyright (c) 2007, 2008, 2009, 2010 Nicholas Marriott <nicholas.marriott@gmail.com>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF MIND, USE, DATA OR PROFITS, WHETHER
 * IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING
 * OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
/*
 * The fixed VIS_OCTAL|VIS_CSTYLE|VIS_TAB|VIS_NL (+VIS_DQ) rendering below is derived
 * from compat/vis.c at that revision.
 *
 * Copyright (c) 1989, 1993
 * The Regents of the University of California. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */
#include "commands/command_display.hpp"

#include "text/utf8.hpp"

#include <cctype>

namespace tmux_cxx::commands {
std::string escape_display_text(std::string_view source, bool double_quoted) {
    std::string escaped;
    escaped.reserve(source.size());
    for (std::size_t index = 0; index < source.size(); ++index) {
        const auto byte = static_cast<unsigned char>(source[index]);
        if (byte >= 0xc2 && byte <= 0xf4) {
            const std::size_t length = byte < 0xe0 ? 2 : byte < 0xf0 ? 3 : 4;
            if (length <= source.size() - index && text::valid_utf8(source.substr(index, length))) {
                escaped.append(source.substr(index, length));
                index += length - 1;
                continue;
            }
        }
        const auto next = index + 1 < source.size() ? static_cast<unsigned char>(source[index + 1])
                                                    : static_cast<unsigned char>(0);
        if (double_quoted && byte == '$' &&
            (std::isalpha(next) != 0 || next == '_' || next == '{')) {
            escaped += "\\$";
        } else if (byte >= 0x20 && byte <= 0x7e) {
            if (byte == '\\' || (double_quoted && byte == '"'))
                escaped += '\\';
            escaped += static_cast<char>(byte);
        } else {
            char control = '\0';
            switch (byte) {
            case '\n':
                control = 'n';
                break;
            case '\r':
                control = 'r';
                break;
            case '\b':
                control = 'b';
                break;
            case '\a':
                control = 'a';
                break;
            case '\v':
                control = 'v';
                break;
            case '\t':
                control = 't';
                break;
            case '\f':
                control = 'f';
                break;
            }
            escaped += '\\';
            if (control != '\0') {
                escaped += control;
            } else {
                escaped += static_cast<char>('0' + ((byte >> 6) & 7));
                escaped += static_cast<char>('0' + ((byte >> 3) & 7));
                escaped += static_cast<char>('0' + (byte & 7));
            }
        }
    }
    return escaped;
}

std::string escape_argument(std::string_view argument) {
    if (argument.empty())
        return "''";
    char quotes = '\0';
    if (argument.find_first_of(" #';${}%") != argument.npos)
        quotes = '"';
    else if (argument.find_first_of(" \"") != argument.npos)
        quotes = '\'';
    if (argument.size() == 1 && argument.front() != ' ' &&
        (quotes != '\0' || argument.front() == '~'))
        return std::string{"\\"} + argument.front();
    auto escaped = escape_display_text(argument, quotes == '"');
    if (quotes != '\'' && escaped.starts_with('~'))
        escaped.insert(escaped.begin(), '\\');
    if (quotes != '\0') {
        escaped.insert(escaped.begin(), quotes);
        escaped += quotes;
    }
    return escaped;
}
} // namespace tmux_cxx::commands
