/*
 * Initial naming follows args_escape, utf8_strvis, parse_window_name, and clean_name in
 * arguments.c, utf8.c, names.c, and tmux.c at tmux 3.7 revision
 * 81f88f8517c9fc5371b56cf117530c6b477c96ac. One shell-command string is one argv item;
 * display escaping and bytewise name trimming do not interpret shell syntax.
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
#include "window/window_name.hpp"

#include "commands/command_display.hpp"
#include "text/utf8.hpp"

#include <algorithm>
#include <cctype>

namespace tmux_cxx {

bool valid_window_name(std::string_view name) {
    return !name.empty() && name.size() <= 128 && text::valid_utf8(name) &&
           std::ranges::none_of(
               name, /** @brief Reject ASCII control bytes in shared-window names. */
               [](unsigned char byte) { return byte < 0x20 || byte == 0x7f; });
}

Result<std::string> default_window_name(std::string_view command) {
    if (command.find('\0') != command.npos)
        return std::unexpected(
            TmuxError{TmuxErrorCode::invalid_argument, "window command contains NUL"});
    const auto escaped = commands::escape_argument(command);
    std::string_view name = escaped;
    if (name.starts_with('"'))
        name.remove_prefix(1);
    name = name.substr(0, name.find('"'));
    if (name.starts_with("exec "))
        name.remove_prefix(5);
    while (!name.empty() && (name.front() == ' ' || name.front() == '-'))
        name.remove_prefix(1);
    name = name.substr(0, name.find(' '));
    while (name.size() > 1 && std::isalnum(static_cast<unsigned char>(name.back())) == 0 &&
           std::ispunct(static_cast<unsigned char>(name.back())) == 0)
        name.remove_suffix(1);
    if (name.starts_with('/')) {
        while (name.size() > 1 && name.back() == '/')
            name.remove_suffix(1);
        const auto separator = name.rfind('/');
        if (separator + 1 < name.size())
            name.remove_prefix(separator + 1);
    }
    if (!valid_window_name(name))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "initial window name is invalid or exceeds 128 bytes"});
    std::string cleaned{name};
    std::replace(cleaned.begin(), cleaned.end(), ':', '_');
    std::replace(cleaned.begin(), cleaned.end(), '.', '_');
    auto result = commands::escape_display_text(cleaned, false);
    if (!valid_window_name(result))
        return std::unexpected(TmuxError{TmuxErrorCode::invalid_argument,
                                         "initial window name is invalid or exceeds 128 bytes"});
    return result;
}
} // namespace tmux_cxx
