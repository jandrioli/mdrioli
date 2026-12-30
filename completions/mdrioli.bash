# bash completion for mdrioli (made by: mdrioli completion bash)
# shellcheck shell=bash disable=SC2207
_mdrioli() {
  local cur=${COMP_WORDS[COMP_CWORD]}
  local prev=${COMP_WORDS[COMP_CWORD-1]}
  local command=""
  local index=1
  COMPREPLY=()
  case ${prev} in
    -s | --style)
      COMPREPLY=($(compgen -W "ascii auto dark dracula light notty pink tokyo-night" -- "${cur}") $(compgen -f -- "${cur}"))
      compopt -o filenames 2> /dev/null
      return
      ;;
    --config)
      COMPREPLY=($(compgen -f -- "${cur}"))
      compopt -o filenames 2> /dev/null
      return
      ;;
    -w | --width)
      return
      ;;
  esac
  while ((index < COMP_CWORD)); do
    case ${COMP_WORDS[index]} in
      -s | --style | --config | -w | --width) index=$((index + 1)) ;;
      -*) ;;
      *)
        command=${COMP_WORDS[index]}
        break
        ;;
    esac
    index=$((index + 1))
  done
  if [[ ${command} == completion && $((COMP_CWORD - index)) -eq 1 ]]; then
    COMPREPLY=($(compgen -W "bash fish powershell zsh" -- "${cur}"))
  elif [[ ${command} == help && $((COMP_CWORD - index)) -eq 1 ]]; then
    COMPREPLY=($(compgen -W "completion config help" -- "${cur}"))
  elif [[ ${cur} == -* ]]; then
    COMPREPLY=($(compgen -W "-a --all --config -h --help -l --line-numbers -p --pager -n --preserve-new-lines -s --style -t --tui -v --version -w --width --gradient --live --no-haze --no-links --allow-large-input" -- "${cur}"))
  elif [[ -z ${command} ]]; then
    COMPREPLY=($(compgen -W "completion config help" -- "${cur}") $(compgen -f -- "${cur}"))
    compopt -o filenames 2> /dev/null
  fi
}
complete -F _mdrioli mdrioli
