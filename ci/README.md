# ci

What the library's own build needs, with no project around it: `config/` holds
the headers of an Anybus Studio configuration with IO channels and a message
channel, and `settings/` an `abo_settings.h` that keeps every default.

```
cmake --preset ci
cmake --build --preset ci
```
