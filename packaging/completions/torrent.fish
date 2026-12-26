# Completes the torrent command in fish.

function __torrent_complete
    set -l words (commandline -opc)
    set -l word (commandline -ct)
    set -l program (string replace -r '^~' $HOME -- $words[1])
    set -l lines ($program __complete "=$word" $words[2..-1] 2>/dev/null)
    # In "--output=folder", only the part after the "=" is a path.
    set -l option (string match -r -- '^--[^=]*=' $word; or echo '')
    set -l path (string replace -r -- '^--[^=]*=' '' $word)
    switch "$lines[1]"
        case :files
            for file in (__fish_complete_path $path)
                set -l name (string split -f1 \t -- $file)
                if string match -qr -- '/$' $name; or string match -qi -- '*.torrent' $name
                    echo $option$file
                end
            end
        case :folders
            for folder in (__fish_complete_directories $path)
                echo $option$folder
            end
        case '*'
            printf '%s\n' $lines
    end
end

complete -c torrent -f -k -a '(__torrent_complete)'
