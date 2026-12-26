# Standoff ESP — Web Build

## Nasil APK olur (GitHub Actions ile)

1. GitHub'da yeni bir repo ac (public veya private).
2. Bu klasordeki tum dosyalari repoya yukle (web arayuzunde `Add file > Upload files`).
   - `app/src/main/assets/` klasoru CI'da otomatik olusur, senin eklemene gerek yok.
3. `main` dalina push et.
4. Repo -> `Actions` -> `Build APK` calismasi -> bitince `standoffesp-apk` artifact'ini indir.
5. `app-debug.apk` cihaza kur.

## Cihazda

1. APK'yi ac -> `KUR` (root/Magisk gerekli).
2. `Ekran Ustu Panel` -> overlay izni ver.
3. Reboot -> oyunu ac.

## Notlar

- Zygisk modulu C++ (NDK) ile CI'da derlenir. ImGui ve zygisk.hpp CI tarafindan indirilir.
- ESP icindeki oyuncu/kamera offsetleri ornek/placeholder'dir; gercek IL2CPP offsetleri eklenmeden kareler dekoratif kalir.
