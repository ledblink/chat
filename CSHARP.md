# C# na SHITBOX (`.cs`)

Okrojony C#: bez klas, instrukcje piszesz od razu w pliku. Jeśli zdefiniujesz funkcję `Main()`, uruchomi się na końcu.
Pliki wgrywasz do `/user/exec` i uruchamiasz z menu **Executables** albo komendą `run plik.cs`.

## Język

- Typy: `int`, `float` (`double` działa jak `float`), `bool`, `char`, `byte`, `string`, `Image`, `var`
- Tablice: `int[] a = { 1, 2 };`, `new float[10]`, `a[i]`, `a.Length` (nie ma tablic obrazów)
- `const`, `if`/`else`, `while`, `do`, `for`, `break`, `continue`, `return`, `? :` (obie strony tego samego typu, np. `ok ? 3f : 0.7f`)
- Operatory: `+ - * / % & | ^ ~ << >> && || ! == != < > <= >= ++ --` oraz `+=`, `-=` itd.
- Funkcje do 8 parametrów, także rekurencyjne: `int Add(int a, int b) { return a + b; }`
- Napisy: `"a" + 5`, `$"x={x} y={y:F2}"`, `s.Length`, `s[0]`, `Substring`, `IndexOf`, `Contains`, `ToUpper`, `ToLower`, `ToString`
- Rzutowanie: `(int)x`, `(float)x`, `(byte)x`, `(char)x`, `int.Parse(s)`, `float.Parse(s)`

Zmienna globalna musi być zadeklarowana wyżej niż funkcja, która jej używa.

Nie ma: klas, struktur, `switch`, `foreach`, wyjątków, `List`, `long`, LINQ.

## Biblioteki

| `using` | Co daje |
|---|---|
| `System` | `Console.Write(x)`, `Console.WriteLine(x)`, `Thread.Sleep(ms)`, `Environment.TickCount`, `Random.Next(max)`, `Random.Next(min, max)`, `Math.Abs/Min/Max/Clamp/Sqrt/Sin/Cos/Atan2/Pow/Floor/Ceiling/Round/PI` |
| `Display` | `Clear()`, `Show()`, `SetColor(c)`, `DrawPixel(x,y)`, `DrawLine(x1,y1,x2,y2)`, `DrawRect(x,y,w,h)`, `FillRect(x,y,w,h)`, `DrawCircle(x,y,r)`, `FillCircle(x,y,r)`, `DrawText(x,y,tekst)`, `DrawText(x,y,tekst,rozmiar)`, `Width`, `Height` |
| `Images` | typ `Image`, `Images.Draw(x,y,obraz)`, `Images.Draw(x,y,szer,wys,bajty)`, `obraz.Width`, `obraz.Height` |
| `Serial` | `Write(x)`, `WriteLine(x)`, `Available()`, `Read()`, `ReadLine()` (115200) |
| `Input` | `Ok`, `Up`, `Down`, `Left`, `Right` (trzymany) i `OkPressed`, `UpPressed`... (nowe naciśnięcie), `Use()`, `Release()` |
| `Sound` | `Beep(Hz, ms)`, `Stop()` |
| `UI` | `Home()`, `Games()`, `Apps()`, `Settings()`, `Exit()`, `Lock()`, `Unlock()`, `IsLocked`, `TopBar(tekst)`, `Message(tekst)` |

- Ekran ma 128x64. Rysunek pojawia się dopiero po `Display.Show()`. Kolory: 0 czarny, 1 biały, 2 odwrócenie.
- `Console` pisze na ekran wyników i do terminala, `Serial` tylko do portu szeregowego.
- `Serial.Read()` zwraca `-1`, gdy nie ma danych. `Serial.ReadLine()` czeka na całą linię.

## Obrazy w kodzie

```csharp
using Images;
using Display;

Image arrow = {
    "..#..",
    ".###.",
    "#####"
};
byte[] box = { 0xFF, 0x81, 0x81, 0xFF };   // 8x4, 1 bit = 1 piksel

Images.Draw(10, 10, arrow);
Images.Draw(40, 10, 8, 4, box);
Display.Show();
```

W `Image` znaki `.`, spacja, `0` i `_` to zgaszony piksel, każdy inny to zapalony.

## Sterowanie interfejsem (`using UI;`)

- `UI.Home()` kończy program i otwiera menu główne. `UI.Games()`, `UI.Apps()` i `UI.Settings()` otwierają inne menu, a `UI.Exit()` wraca tam, skąd uruchomiono program.
- `UI.Lock()` blokuje wyjście przyciskiem LEWO, także przytrzymaniem. `UI.Unlock()` odblokowuje. `UI.IsLocked` mówi, czy blokada działa.
- `UI.TopBar("Tytuł")` rysuje górny pasek jak w systemie, `UI.Message("Tekst")` ramkę z tekstem na środku. Oba wymagają `using Display;` i `Display.Show()`.
- Awaryjne wyjście z zablokowanego programu: LEWO + PRAWO razem przez 3 s. Ctrl+C w terminalu też działa.

## Zamykanie programu

- LEWO kończy program. Z `using Input;` LEWO należy do programu, a kończy go przytrzymanie przez 1,5 s.
- `Input.Release()` oddaje LEWO systemowi (jedno naciśnięcie kończy program), a `Input.Use()` zabiera je z powrotem.
- Ctrl+C w terminalu działa zawsze, `kill` tylko gdy program nie używa `Serial`.
- Po zakończeniu programu rysującego ostatni obraz zostaje do naciśnięcia OK lub LEWO.

## Sterowanie z terminala

Te polecenia działają przez kabel (Serial) i przez WiFi.

| Polecenie | Działanie |
|---|---|
| `ui home` | menu główne; są też `games`, `apps`, `settings`, `exec`, `files`, `uploader`, `audio`, `clock`, `hotspot`, `remote` |
| `ui lock ["napis"]` | pusty ekran z napisem (domyślnie „Remotely Blocked”), przyciski wyłączone do `ui unlock` albo restartu |
| `ui unlock`, `ui status` | odblokowanie, stan blokady |
| `ui press ok\|up\|down\|left\|right [ms]` | wciska przycisk na podany czas |
| `remote password "haslo"` | hasło zdalnego terminala, 6-63 znaki |
| `remote on`, `remote off`, `remote status` | włącza, wyłącza, pokazuje adres |

Zdalny terminal jest pod `http://<ip>/terminal`. Połączenie to zwykłe HTTP, więc hasło da się podsłuchać w tej samej sieci.
