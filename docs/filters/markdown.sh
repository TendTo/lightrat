#!/bin/bash

# Unused
readonly regex_match_math_double='^\$\$$'
readonly regex_substitute_math_double='\\f$$'

readonly regex_match_math_split='\$(.)\$'
readonly regex_substitute_math_split='$ \1 $'

readonly regex_match_math='(([^$])\$|^\$([^$]))'
readonly regex_substitute_math='\2\\f$\3'

readonly regex_match_slash_curly_math='([^\])\\(\{|\})'
readonly regex_substitute_slash_curly_math='\1\\\\\2'

# KNOWN LIMITATION: breaks if the character ` is used in the mermaid code
readonly regex_match_mermaid='```mermaid\n([^\`]*)```'
readonly regex_substitute_mermaid="<pre class='mermaid'>\n\1<\/pre>"

# The documentation already shows the logo, so remove the one in the README title, wherever it is hosted
readonly regex_title_logo='<img alt="Icon" src="[^"]*logo\.svg"[^>]*> ?'

# Fenced code blocks, whose content must be left untouched, e.g., `$(pwd)` in shell commands
readonly regex_code_fence='^[[:space:]]*```'

# KNOWN LIMITATION: `$` in inline code outside fenced blocks is still treated as math
cat "${1}" \
| sed -E \
    -e "/$regex_code_fence/,/$regex_code_fence/!{" \
    -e "s/$regex_match_math_split/$regex_substitute_math_split/g" \
    -e "s/$regex_match_slash_curly_math/$regex_substitute_slash_curly_math/g" \
    -e "s/$regex_match_math/$regex_substitute_math/g" \
    -e "}" \
    -e "s/$regex_title_logo//g" \
| sed -E -z  \
    -e "s/$regex_match_mermaid/$regex_substitute_mermaid/g"
