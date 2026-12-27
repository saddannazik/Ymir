# Traduções do Visionmir

- `t*.py`: tabelas de tradução (português, inglês, espanhol). O texto em português é a chave, igual ao que está no código.
- `gen.py`: gera `apps/ymir-sdl3/src/app/i18n_table.hpp` a partir das tabelas:
  `python gen.py ../../apps/ymir-sdl3/src/app/i18n_table.hpp`
- `wrap_tr.py`: coloca `TR(...)` em volta dos textos das chamadas do ImGui num arquivo.
