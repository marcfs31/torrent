# Completes the torrent command in bash. It also works in the bash 3.2 of macOS.

_torrent() {
    local word line kind before=() i

    # Bash splits words at "=" and ":", so this puts them together again.
    word=
    for ((i = 1; i <= COMP_CWORD; i++)); do
        case ${COMP_WORDS[i]} in
            [=:]*) word+=${COMP_WORDS[i]} ;;
            *)
                if [[ $word == *[=:] ]]; then
                    word+=${COMP_WORDS[i]}
                else
                    ((i > 1)) && before+=("$word")
                    word=${COMP_WORDS[i]}
                fi
                ;;
        esac
    done

    COMPREPLY=()
    kind=
    while IFS= read -r line; do
        case $line in
            :*) kind=$line ;;
            *) COMPREPLY+=("${line%%$'\t'*}") ;;
        esac
    done < <("${COMP_WORDS[0]/#\~/$HOME}" __complete "=$word" ${before[@]+"${before[@]}"} 2> /dev/null)

    # Bash only replaces the part after the last "=".
    if [[ $word == --*=* ]]; then
        word=${word#*=}
        COMPREPLY=(${COMPREPLY[@]+"${COMPREPLY[@]#*=}"})
    fi
    [[ -n $kind ]] || return 0
    # Without this, spaces in names are not escaped. Bash 3.2 does not have it.
    type compopt &> /dev/null && compopt -o filenames -o default
    while IFS= read -r line; do
        if [[ -d ${line/#\~/$HOME} || ($kind == :files && $line == *.[tT][oO][rR][rR][eE][nN][tT]) ]]; then
            COMPREPLY+=("$line")
        fi
    done < <(compgen -f -- "$word")
}

if type compopt &> /dev/null; then
    complete -F _torrent torrent
else
    complete -o filenames -o default -F _torrent torrent
fi
