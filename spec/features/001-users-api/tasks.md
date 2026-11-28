# Tasks — Users API

> **Estado:** desglose actualizado conforme a las decisiones **D1–D23** aprobadas. Las tareas marcadas `[x]` tienen evidencia de implementación y, cuando aplica, de compilación/prueba en esta sesión. Las tareas `[ ]` siguen pendientes o bloqueadas y no se marcan por inferencia.
>
> **Evidencia global de esta sesión:** build Windows/MSVC correcto y CTest **20/20**. Linux/GCC, ThreadSanitizer, cobertura, pruebas funcionales del sistema y OpenTelemetry **no** verificados.

## Etapa 0 — Decisiones de entrada

- [x] **G0.1 — Contrato de usuario**
  **Estado:** aprobado por D1–D4 (campos, validaciones, identidad, unicidad y versiones). Registrado en `spec.md` y `users-api/SPEC.md`.

- [x] **G0.2 — Contrato REST**
  **Estado:** aprobado por D17–D18 (rutas, códigos, errores, 405 y semántica de reintentos). La extensión `405 method_not_allowed` fue aprobada explícitamente durante el desarrollo.

- [x] **G0.3 — Plataforma de compilación V1**
  **Estado:** Windows/MSVC verificado. GCC/Linux definido por D23 pero **no validado** en esta máquina (sin GCC/Clang ni WSL).

- [ ] **G0.4 — Interfaces transversales**
  **Estado:** parcial. Identidad y no autenticación resueltas por D18. Pendientes: mecanismo receptor OpenTelemetry (D21) y contrato de cuota con Metadata/Streaming (D19–D20).

- [ ] **G0.5 — Verificación y empaquetado del componente**
  **Estado:** pendiente. Existen comandos de build y pruebas, pero no un artefacto de empaquetado ni CI acordados.

- [x] **G0.6 — Garantías de persistencia y escritor**
  **Estado:** aprobado por D10–D15 (sync por escritura, escritor único por directorio, degradación tras fallo). Sin WAL.

## Etapa 1 — Compilación

- [x] **P1.1 — Compilación en C++**
  **Evidencia:** `cmake --build <build> --config Debug --parallel 4` correcto; ejecutables `tecflix_users` y `tecflix_users_tests`. Persisten advertencias `MSB8029` por la ruta temporal del build.

- [x] **P1.2 — Configuración del almacenamiento**
  **Evidencia:** `Config::fromEnvironment` lee `TECFLIX_USERS_PORT`, `TECFLIX_USERS_DATA_DIR`, `TECFLIX_USER_QUOTA_BYTES`, `TECFLIX_USERS_PAGE_CACHE`, `TECFLIX_USERS_FSYNC` y `TECFLIX_USERS_CORS_ORIGIN`, con error controlado ante valores inválidos.

## Etapa 2 — Persistencia y formatos

- [x] **P2.1 — Frame canónico** (`FrameCodec`) — round-trip probado, incluidos campos máximos y delete.
- [x] **P2.2 — Lectura y validación de frames** — CRC, longitudes y coherencia; mutación de cada byte detectada.
- [x] **P2.3 — Append y lectura secuencial** (`DataLog`, `NativeFileSystem`) — append tras reapertura verificado; `pread` no mueve el offset y `append` reposiciona al final bajo mutex.
- [x] **P2.4 — Pruebas de formato y archivo** — `test_core.cpp` y `test_repository.cpp`.

## Etapa 3 — B-tree persistente

- [x] **P3.1 — Operaciones del B-tree en disco** (`BTreeIndex`) — búsqueda, inserción y actualización de referencia con grado `t=63`.
- [x] **P3.2 — Persistencia, carga y validación** (`PageFile`) — CRC por página, metadatos y validación estructural.
- [x] **P3.3 — Pruebas del B-tree** — split en el límite de grado, reapertura y 100 000 operaciones aleatorias contra referencia.
- [x] **P3.4 — Fallo y reconstrucción** — índice temporal validado y reemplazo atómico; reconstrucción interrumpida no se acepta.

## Etapa 4 — Recuperación y reconstrucción (sustituye la etapa WAL)

- [x] **P4.1 — Validación integral de `users.dat`** — secuencias contiguas, CRC, longitudes y coherencia lógica; corrupción interior impide arrancar.
- [x] **P4.2 — Truncado de cola D13** — solo una cola final incompleta o con CRC inválido exactamente al final se trunca al último frame válido.
- [x] **P4.3 — Reconstrucción del índice** — `users.idx.tmp` validado, sincronizado y reemplazado atómicamente; el índice persistido se valida antes de habilitar el servicio.
- [x] **P4.4 — Estado de disponibilidad** — el listener se crea después de `repository.start()` (D12); un fallo de recuperación termina el proceso antes de escuchar.
- [x] **P4.5 — Pruebas de recuperación** — prefijos truncados en cada posición, CRC final frente a corrupción interior y replay tras fallo de escritura del índice.
- [x] **P4.6 — Pruebas de interrupción** — `RecoversEveryIncompleteFinalFramePrefix`, `RepairsCrcInvalidFinalFrameButNotInteriorCorruption`, `FatalIndexWriteAfterCommitIsReplayedOnRestart`.
- [x] **P4.7 — Errores durante recuperación** — el servicio no queda disponible si la validación o reconstrucción falla.
- [x] **P4.8 — Lock de proceso** — `PreventsASecondProcessWriterForTheSameDirectory`.

## Etapa 5 — Lógica de usuarios

- [x] **P5.1 — Registro** — validación, normalización, unicidad y `409` ante duplicado; concurrencia cubierta.
- [x] **P5.2 — Actualización** — reemplazo completo, versión incrementada solo ante cambio efectivo, `404`/`409` según corresponda.
- [x] **P5.3 — Consulta** — por ID y por correo exacto normalizado; inexistencia distinguida.
- [ ] **P5.4 — Cobertura unitaria ≥90 %** — pruebas funcionales presentes, pero **no hay informe de cobertura**; requiere toolchain con `--coverage` (GCC/Clang).

## Etapa 6 — API REST

- [x] **P6.1 — Adaptador REST D17** — rutas, métodos, formatos y estados.
- [x] **P6.2 — Traducción de errores** — error uniforme, `invalid_id`, `payload_too_large`, `unsupported_media_type`, `not_found`, `method_not_allowed`, `503`.
- [x] **P6.3 — Integración REST del componente** — `test_api.cpp` cubre registro, consultas, actualización idempotente, eliminación, errores y CORS.
- [x] **P6.4 — Solicitudes repetidas (D18)** — GET/PUT reintentables; PUT idéntico no-op; DELETE repetido `404`; POST no se reintenta a ciegas.
- [x] **P6.5 — 405 con cuerpo** — rechazo con `Connection: close` y prueba de regresión keep-alive.

## Etapa 7 — OpenTelemetry

- [ ] **P7.1 — Integrar SDK/exportador OpenTelemetry**
  **Estado:** bloqueada. Requiere autorización de dependencia y coordinación con Platform. El colector Prometheus manual no satisface el requisito.
- [ ] **P7.2 — Verificar emisión y recepción** — bloqueada por P7.1.

## Etapa 8 — Pruebas transversales del componente

- [x] **P8.1 — Persistencia y reinicio controlado** — reapertura y recuperación verificadas.
- [x] **P8.2 — Concurrencia** — duplicado concurrente y lectores intercalados con escrituras, con caché de capacidad 1 para forzar expulsiones LRU.
- [ ] **P8.3 — Informe de cobertura** — pendiente de toolchain; no se sustituye por pruebas de integración.

## Etapa 9 — Integración entre componentes

- [ ] **P9.1 — Validar identidad con consumidores** — bloqueada: Metadata/Streaming/frontend no están integrados en este checkout.
- [ ] **P9.2 — Contrato de cuota** — bloqueada por D19–D20 (multipart, longitud desconocida, reserva/liberación).
- [ ] **P9.3 — Interfaz para el pipeline global** — parcial: build y pruebas documentados; falta artefacto de empaquetado acordado.

## Etapa 10 — CI del componente

- [ ] **P10.1 — CI de compilación y empaquetado** — pendiente; no se crean workflows desde esta feature sin coordinación.
- [ ] **P10.2 — Pruebas en CI** — pendiente.
- [ ] **P10.3 — Integración con CI global** — depende de Platform.

## Evidencia de validación

Ejecutado en esta sesión (Windows/MSVC, generador Visual Studio 18 2026):

```
cmake --build C:\Users\jeijo\AppData\Local\Temp\opencode\users-api-build --config Debug --parallel 4
ctest --test-dir C:\Users\jeijo\AppData\Local\Temp\opencode\users-api-build -C Debug --output-on-failure
```

Resultado: compilación correcta y **20/20 pruebas**. Incluye 100 000 operaciones aleatorias del B-tree, recuperación por prefijos, CRC final, degradación, concurrencia, lock de proceso, append tras reapertura, REST y la regresión de conexión keep-alive tras 405.

Reproducción manual del defecto corregido (socket TCP crudo contra el ejecutable): antes del arreglo, un `PATCH /health` con cuerpo de 6000 bytes dejaba la conexión keep-alive abierta y la siguiente petición recibía `400`; después, la respuesta 405 incluye `Connection: close`, el servidor cierra el socket y una conexión nueva recibe `200`.

## Bloqueos vigentes

- SDK/exportador OpenTelemetry y mecanismo receptor (D21).
- Contrato de cuota y longitud en multipart con Metadata/Streaming (D19–D20).
- Entorno Linux/GCC y ThreadSanitizer.
- Herramienta de cobertura y umbral del 90 % (requisito V2.0).
- Pruebas funcionales del sistema y CI global.
- Empaquetado del componente.

Ninguno de estos bloqueos autoriza resolver decisiones por inferencia ni modificar otros componentes.
