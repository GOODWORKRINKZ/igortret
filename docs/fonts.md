# Растровые шрифты рамки

Таблицы `include/display/GlyphTables.h` содержат подмножество ISO 10646 из шрифтов X.Org misc-fixed (пакет Debian `xfonts-base`): 10x20, 8x13B и 6x10. В свойствах каждого исходного шрифта указано «Public domain font. Share and enjoy.» либо «Public domain terminal emulator font. Share and enjoy.». Младший бит строки — левая точка глифа. Есть русский алфавит с Ё/ё, ASCII и знаки температуры и времени; отсутствующий знак рисуется как вопросительный.
