# Plan — Users API

> **Estado documental:** plan técnico que describe la implementación V1 conforme a las decisiones **D1–D23** aprobadas por el usuario. Sustituye la propuesta anterior basada en WAL, que no forma parte de las decisiones aprobadas. No añade requisitos funcionales ni aprueba por sí solo `spec.md` o `tasks.md`.
>
> **Estado de implementación:** build Windows/MSVC y CTest **20/20** ejecutados en esta sesión. Linux/GCC, ThreadSanitizer, cobertura y OpenTelemetry no verificados.

## 1. Objetivo

Implementar Users API en C++ respetando:

- Los requisitos del PDF: API REST, registro/actualización/consulta, archivo binario, árbol B en disco y OpenTelemetry.
- Las decisiones D1–D23 aprobadas.
- La separación de responsabilidades: Users no autentica (D18), no hace enforcement de cuota (D19–D20) ni replica en V1 (D22).

## 2. Organización del componente

```
users-api/
  CMakeLists.txt
  include/users/    Interfaces, tipos, repositorio, servicio, servidor, métricas
  src/              Implementación
  tests/            GoogleTest (unitarias, repositorio, REST)
  third_party/      cpp-httplib 0.18.3, nlohmann/json 3.11.3
```

Capas lógicas:

1. **Adaptador REST** (`ApiServer`): valida estructura, aplica el contrato D17 y traduce resultados a HTTP.
2. **Servicio** (`UserService`): valida y normaliza reglas de usuario; coordina el repositorio.
3. **Repositorio** (`UserRepository`): lock de proceso, commit, recuperación, estado de disponibilidad y degradación.
4. **Almacenamiento** (`DataLog`, `FrameCodec`, `PageFile`, `BTreeIndex`, `NativeFileSystem`): formato binario, B-tree y E/S tras interfaces inyectables.
5. **Observabilidad** (`PrometheusMetrics`): métricas D21 en texto Prometheus.

## 3. Persistencia

### 3.1 Archivo de datos

`users.dat`: cabecera de 16 bytes (`TFXU`, versión 1, reservado) y frames append-only con `magic`, `seq`, `op`, `schema_version`, `key`, `payload_len`, `payload` y `crc32`. La codificación es explícita, little-endian, sin volcar structs. El frame se construye en memoria y se escribe en una sola operación.

Cada actualización almacena un snapshot completo; DELETE añade un tombstone con fecha. No hay compactación en V1.

### 3.2 B-tree

`users.idx` con páginas de 4096 bytes y CRC por página; grado mínimo `t=63`. La página 0 guarda metadatos (magic `TFXI`, versión, raíz, total de páginas, secuencia informativa). Caché LRU write-through con capacidad configurable.

El índice es derivado: se reconstruye desde `users.dat` en cada arranque. Las escrituras del índice se hacen en su offset posicional; los frames de datos nunca se modifican salvo el truncado de cola de D13.

### 3.3 Sincronización

Windows usa `FlushFileBuffers`; Linux usa `fsync` en cada escritura y sincroniza el directorio al crear `users.dat`. El sync está activo por defecto; `TECFLIX_USERS_FSYNC=0` se rechaza en ejecución normal y solo se desactiva por inyección en pruebas.

## 4. Commit y degradación

1. Validar la solicitud.
2. Tomar el lock exclusivo del repositorio.
3. Comprobar existencia y unicidad de correo.
4. Añadir el frame a `users.dat` y sincronizar.
5. Actualizar el B-tree y el mapa de correos.
6. Responder éxito.

Si el append o el sync falla: se intenta truncar al último offset confirmado, no se reintenta el sync y el repositorio pasa a **degradado** (lecturas disponibles, escrituras `503`). Si el B-tree falla después del commit del frame, se invoca el manejador fatal y el proceso termina; al reiniciar, el índice se reconstruye.

## 5. Recuperación y reconstrucción

En cada inicio, con el lock de proceso adquirido:

1. Validar la cabecera de `users.dat`.
2. Recorrer frames comprobando longitud, CRC, contigüidad de secuencia y coherencia lógica (crear/actualizar/eliminar, versiones, unicidad de correo).
3. Si la cola final está incompleta o su CRC es inválido exactamente al final, truncarla al último frame válido (D13) y sincronizar.
4. Reconstruir el estado vigente por identidad.
5. Construir un índice nuevo en `users.idx.tmp`, validarlo, sincronizarlo y reemplazar `users.idx` atómicamente.
6. Abrir el índice definitivo, validarlo y marcar el repositorio como listo.

Una reconstrucción interrumpida nunca se acepta: el índice temporal se descarta al reiniciar y se reconstruye de nuevo. Corrupción interior, longitudes fuera de límite, secuencias no contiguas o incoherencias lógicas impiden arrancar.

**No hay WAL.** La durabilidad depende de la sincronización del archivo de datos; el índice es reproducible desde él.

## 6. Concurrencia

- Un proceso escritor por directorio (`users.lock`).
- `std::shared_mutex` del repositorio: escrituras exclusivas, consultas compartidas.
- `BTreeIndex` protege su caché y su lista LRU con un mutex interno, de modo que las consultas concurrentes no mutan estructuras compartidas sin sincronización.
- Orden de locks: repositorio → caché del índice → `PageFile`/filesystem. No hay llamadas inversas desde el filesystem ni desde las métricas.

## 7. Adaptador REST

- Rutas y códigos según D17.
- Cuerpo máximo 8 KiB; `Content-Type` obligatorio para POST/PUT.
- Error uniforme `{"error":{"code","message"}}`.
- `405 method_not_allowed` para métodos no permitidos en rutas conocidas, con `Connection: close` porque el cuerpo aún no se ha leído.
- CORS configurable y preflight con métodos y cabeceras declarados.
- `/health` devuelve `503` solo si el repositorio no está listo una vez que el listener está activo. Durante el arranque el puerto permanece cerrado (D12).

## 8. Observabilidad

`/metrics` expone contadores, gauges e histogramas en texto Prometheus: peticiones y duración HTTP por ruta/método/estado, excepciones, escrituras por operación y resultado, usuarios, bytes de datos, lecturas/escrituras de páginas del B-tree, duración de recuperación y truncados.

El requisito de OpenTelemetry (trazas y métricas) no se satisface con este colector manual. La integración del SDK/exportador requiere autorización de dependencia y coordinación con Platform; no se implementa aquí.

## 9. Cuota e integración

Users asigna `cuota_bytes` al crear y no mide consumo ni bloquea subidas. El enforcement corresponde a Streaming y la medición a Metadata según D19–D20; el contrato exacto (multipart, longitud desconocida, reserva/liberación) sigue abierto. No se modifica ningún otro componente desde esta feature.

## 10. V2

D22 queda diferido. `IReplicator`/`NullReplicator` reservan el punto de extensión, sin protocolo ni endpoints. La persistencia local y el escritor único no resuelven redundancia entre nodos.

## 11. Verificación

Suites existentes (`users-api/tests/`):

| Suite | Cobertura |
|---|---|
| `test_core.cpp` | IDs, frames y CRC, validación, métricas |
| `test_repository.cpp` | CRUD, recuperación por prefijos truncados, CRC final frente a corrupción interior, degradación, replay tras fallo de índice, concurrencia, lock de proceso, append tras reapertura |
| `test_api.cpp` | Integración REST del componente: registro, consultas, actualización idempotente, eliminación, errores, 405 y regresión de conexión keep-alive |

Resultados de esta sesión (Windows/MSVC 19.x, generador Visual Studio 18 2026):

```
cmake --build <build> --config Debug --parallel 4      → correcto
ctest --test-dir <build> -C Debug --output-on-failure  → 20/20
```

Comprobaciones **no** ejecutadas: Linux/GCC, ThreadSanitizer, cobertura ≥90 %, pruebas funcionales del sistema, recepción OpenTelemetry.

## 12. Riesgos y limitaciones

| Riesgo | Impacto | Estado |
|---|---|---|
| Un frame final confirmado que se corrompe después se trunca como cola incompleta (D13) | Pérdida del último registro en ese escenario | Aceptado por D13; documentado |
| Sin autenticación, conocer el ID permite operar | Exposición si el servicio se publica sin capa externa | Aceptado por D18; requiere límite de confianza |
| Recuperación completa en cada arranque | Tiempo proporcional al tamaño de `users.dat` | Sin umbral definido por el PDF |
| Sin compactación | Crecimiento del archivo | Fuera de V1 |
| Sin OpenTelemetry | Incumple requisito transversal | Pendiente de autorización |
| POSIX no validado en esta máquina | Riesgo de defecto específico de plataforma | Pendiente de entorno Linux |
| Sin cobertura medida | No se puede afirmar el 90 % | Pendiente de toolchain |

## 13. Trazabilidad de decisiones

| Decisión | Dónde se aplica |
|---|---|
| D1–D4 | `Types.hpp`, `UserValidation`, `UserService`, `ApiServer` (representación) |
| D5 | `FrameCodec`, `DataLog` |
| D6–D9 | `BTreeIndex`, `PageFile` |
| D10–D11 | `UserRepository::commit`, `recover` |
| D12–D13 | `UserRepository::start/recover`, `main.cpp` |
| D14–D15 | `users.lock`, `shared_mutex`, mutex de caché del B-tree |
| D16 | Tombstone en `UserRepository::erase` y reconstrucción |
| D17 | `ApiServer::registerRoutes` |
| D18 | Ausencia de autenticación; semántica de reintentos |
| D19–D20 | Fuera del componente; documentado como pendiente |
| D21 | `PrometheusMetrics`, `/metrics` |
| D22–D23 | `IReplicator`/`NullReplicator`, layout y CMake |
