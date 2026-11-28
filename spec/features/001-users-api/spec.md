# Users API

> **Estado documental:** contrato funcional derivado de los requisitos oficiales del PDF y de las decisiones **D1–D23**, aprobadas explícitamente por el usuario en «Decisiones de arquitectura — Users API (Tecflix)». Este archivo registra el contrato resultante; no declara aprobados como documentos completos `plan.md` o `tasks.md` ni sustituye al PDF oficial.
>
> **Estado de implementación:** build Windows/MSVC correcto y CTest **20/20** ejecutados en esta sesión. Linux/GCC, ThreadSanitizer, cobertura ≥90%, pruebas funcionales integradas y OpenTelemetry **no** están verificados. La evidencia no equivale a aceptación integral de V1.

## 1. Propósito

Users API es un servicio REST escrito en C++ que registra, consulta, actualiza y elimina lógicamente usuarios, con persistencia en un archivo binario (`users.dat`) y búsquedas aceleradas mediante un B-tree clásico en disco (`users.idx`).

## 2. Fuentes y estado de las decisiones

| Fuente | Función | Estado |
|---|---|---|
| `docs/requirements/Proyecto - Tecflix.pdf` | Requisitos oficiales del proyecto | Vigente; fuente primaria |
| «Decisiones de arquitectura — Users API (Tecflix)», D1–D23 | Decisiones del usuario para Users API | **Aprobadas explícitamente** |
| `users-api/SPEC.md` | Registro local del alcance V1 | Derivado de D1–D23 |
| Este archivo | Contrato funcional de la feature | Derivado de D1–D23 |

El PDF exige para Users API un REST API en C++ con registro, actualización y consulta, usuarios en archivo binario y árbol B en disco (p. 2). Su descripción general también enumera eliminación (p. 1); esa ambigüedad quedó resuelta por **D16**. El PDF exige además OpenTelemetry para trazas y métricas en todos los componentes (p. 3).

**Conflictos resueltos por el usuario:**

- **Eliminación:** D16 la incorpora como borrado lógico (tombstone), aunque la sección específica de Users solo enumere registro, actualización y consulta.
- **D12 frente a D17:** D12 exige abrir el puerto solo después de reconstruir el índice; D17 describe `/health` con 503 durante la recuperación. El usuario resolvió que **D12 prevalece**: durante la recuperación inicial el listener está cerrado y no existe respuesta HTTP observable. El 503 de `/health` aplica cuando el servicio ya escucha pero el repositorio no está listo.

## 3. Alcance

### Incluido en V1

- Registro, consulta individual, consulta por correo exacto, actualización de reemplazo completo y eliminación lógica.
- Validación de solicitudes, errores uniformes y CORS configurable.
- Persistencia binaria append-only, B-tree real en disco y recuperación completa antes de escuchar.
- Un único proceso escritor por directorio y lectores concurrentes.
- Métricas de texto Prometheus en `/metrics` (D21).

### Fuera de alcance de V1

- Autenticación, autorización, credenciales, tokens y sesiones (D18).
- Almacenamiento, medición o enforcement de la cuota (D19–D20).
- Integración con Metadata API, Streaming API o frontend.
- Replicación activo–pasivo (D22, diferida).
- SDK/exportador OpenTelemetry (D21; requiere autorización de dependencia).

## 4. Modelo de usuario (D1–D4)

| Campo | Tipo | Regla |
|---|---|---|
| `id` | texto / 16 bytes en disco | Opaco, generado por el servidor, inmutable, nunca reutilizado: `u_` + 32 hex minúsculos |
| `email` | ASCII ≤ 254 bytes | Minúsculas, un único `@` con texto a ambos lados, sin espacios; único entre usuarios vivos |
| `nombre` | UTF-8 1–100 bytes | Sin caracteres de control; se recortan espacios iniciales y finales |
| `cuota_bytes` | u64 | Fijada al crear desde `TECFLIX_USER_QUOTA_BYTES` (2 GiB por defecto); no se modifica por PUT |
| `fecha_registro` | i64 / ISO 8601 UTC | Segundos Unix en disco; cadena ISO 8601 UTC en JSON |
| `actualizado_en` | i64 / ISO 8601 UTC | Igual que `fecha_registro` |
| `version` | u32 | Empieza en 1; aumenta ante un cambio efectivo; un PUT idéntico es no-op |

Users asigna `cuota_bytes`; no mide consumo ni impide subidas. La representación JSON contiene exactamente estos siete campos.

## 5. Requisitos funcionales

### RF-1 Registro

`POST /users` con `{email,nombre}` válidos crea un usuario con `id` nuevo y `version=1`. Un correo ya usado por un usuario vivo se rechaza con `409 email_taken` sin crear un segundo usuario lógico, incluso ante solicitudes concurrentes.

### RF-2 Consulta

`GET /users/{id}` devuelve el estado vigente o `404`. `GET /users?email=<email>` realiza búsqueda exacta normalizada (sin listado) y devuelve `200` o `404`. No se implementan listados, filtros ni paginación.

### RF-3 Actualización

`PUT /users/{id}` reemplaza `email` y `nombre` (ambos obligatorios). Si no hay cambios efectivos, responde `200` con la misma versión (no-op idempotente, D18). Un `id` inexistente devuelve `404`; un correo tomado por otro usuario devuelve `409`.

### RF-4 Eliminación lógica

`DELETE /users/{id}` añade un tombstone, responde `204` y hace que las consultas posteriores devuelvan `404`. El correo queda libre, el `id` no se reutiliza y la reconstrucción del índice no copia usuarios eliminados. Un segundo DELETE devuelve `404` (D18).

### RF-5 Errores

Todas las respuestas de error usan `{"error":{"code":"...","message":"..."}}`. Se distinguen entrada inválida, conflicto, inexistencia, método no permitido, carga excesiva e indisponibilidad, sin exponer detalles internos del almacenamiento.

### RF-6 Observabilidad

`/metrics` expone métricas de texto Prometheus. El requisito transversal de OpenTelemetry (trazas y métricas) **no** se satisface con este colector manual y queda pendiente (D21).

## 6. Contrato REST (D17)

Puerto por defecto `8082` (`TECFLIX_USERS_PORT`). JSON UTF-8 con `Content-Type: application/json`; cuerpo máximo 8 KiB.

| Método y ruta | Cuerpo | Éxito | Errores principales |
|---|---|---|---|
| `POST /users` | `{email,nombre}` | `201` + usuario + `Location: /users/{id}` | `400`, `409 email_taken`, `413`, `415`, `503` |
| `GET /users/{id}` | — | `200` | `400 invalid_id`, `404`, `503` |
| `GET /users?email=<email>` | — | `200` | `400`, `404`, `503` |
| `PUT /users/{id}` | `{email,nombre}` | `200` | `400`, `404`, `409`, `413`, `415`, `503` |
| `DELETE /users/{id}` | — | `204` | `400`, `404`, `503` |
| `GET /health` | — | `200 {"status":"ok"}` | `503` si no está listo |
| `GET /metrics` | — | `200` texto Prometheus | — |

Reglas adicionales:

- Campos desconocidos (incluidos `id` o `cuota_bytes`) se rechazan con `400 unknown_field`.
- Un método no permitido sobre una ruta conocida responde `405 method_not_allowed`. Como el rechazo ocurre antes de leer el cuerpo, la respuesta incluye `Connection: close` y omite `Keep-Alive` para no reinterpretar bytes no leídos como la siguiente solicitud.
- Las rutas desconocidas responden `404 not_found` con el formato uniforme.
- CORS: `Access-Control-Allow-Origin` desde `TECFLIX_USERS_CORS_ORIGIN` (por defecto `*`); el preflight declara `GET, POST, PUT, DELETE, OPTIONS` y `Authorization, Content-Type`.
- Reintentos (D18): GET y PUT son reintentables; PUT idéntico es no-op; DELETE repetido puede devolver `404`; POST no se reintenta a ciegas: el cliente consulta por correo antes de decidir.

## 7. Persistencia y recuperación (D5–D13)

### Archivo de datos

`users.dat` es la única fuente de verdad y es append-only; no hay compactación en V1. Cabecera de 16 bytes: magic `TFXU`, versión física `u16=1` little-endian y 10 bytes reservados en cero. Le siguen frames contiguos con serialización explícita byte a byte (nunca volcado de structs):

| Campo | Tamaño | Contenido |
|---|---:|---|
| magic | 4 | `TFXF` |
| seq | 8 | Secuencia desde 1, contigua |
| op | 1 | 1 crear, 2 actualizar, 3 eliminar |
| schema_version | 2 | 1 |
| key | 16 | ID binario |
| payload_len | 4 | máximo 1024 |
| payload | variable | snapshot completo o fecha de borrado |
| crc32 | 4 | CRC-32 IEEE de los bytes previos del frame |

Cada actualización guarda un snapshot completo, no un delta. El CRC detecta corrupción accidental; no es autenticación.

### B-tree

B-tree clásico de grado mínimo `t=63` (hasta 125 claves por nodo, claves también en nodos internos, split al descender). Cada entrada es `(ID de 16 bytes, offset u64 al frame vigente)`. `users.idx` usa páginas fijas de 4096 bytes con CRC-32; la página 0 contiene magic `TFXI`, versión, tamaño, raíz, total de páginas y secuencia informativa. Caché LRU write-through con capacidad `TECFLIX_USERS_PAGE_CACHE` (256 por defecto).

### Commit

1. Validar la solicitud y tomar el lock exclusivo.
2. Comprobar existencia y unicidad.
3. Añadir el frame al final de `users.dat` y sincronizar (`FlushFileBuffers` en Windows, `fsync` en Linux).
4. Considerar confirmada la operación cuando frame y sync terminan correctamente.
5. Actualizar B-tree y mapa de correos.

Si append o sync falla, se intenta truncar al último offset confirmado, no se reintenta el sync y el proceso queda **degradado**: lecturas continúan y escrituras devuelven `503`. Si el B-tree falla después del commit del frame, el proceso termina y el índice se reconstruye al reiniciar.

### Recuperación (sin WAL)

En **cada inicio** se adquiere el lock de proceso, se valida la cabecera y se recorren secuencias, frames y CRC de `users.dat`; se reconstruye un índice nuevo en `users.idx.tmp`, se valida y se reemplaza atómicamente `users.idx`. **No hay WAL separado ni replay de WAL.**

D13 repara solo una cola final incompleta o con CRC incorrecto exactamente al final, truncándola al último frame válido. CRC o magic inválidos interiores, longitudes mayores a 1024, secuencias no contiguas e incoherencias lógicas impiden arrancar; no hay resincronización.

**Riesgo documentado:** un frame final completo y ya confirmado que se corrompa después es indistinguible de una escritura final incompleta, por lo que D13 puede descartar ese último registro. La garantía frente a ese escenario no está fijada por el PDF; se registra como limitación, no se modifica D13.

## 8. Concurrencia y disponibilidad (D14–D15)

- Un único proceso escritor por directorio mediante `users.lock` (`LockFileEx` en Windows, `flock` en Linux).
- Dentro del proceso, las escrituras toman el `shared_mutex` en modo exclusivo y las consultas en modo compartido.
- El estado de la caché LRU del B-tree se serializa con un mutex interno del índice, de modo que consultas concurrentes no comparten estructuras mutables sin sincronización.
- Las consultas no observan actualizaciones a medio aplicar: el índice apunta al frame vigente solo después del commit.
- Si el servicio no puede garantizar consistencia, no sirve datos de un estado parcial.

## 9. Identificación, no autenticación (D18)

Users no almacena contraseñas, no emite tokens y no autentica ni autoriza. El login interino consulta por correo y obtiene el ID. Otros componentes pueden reenviar `Authorization: Bearer <id>`; Users no lee esa cabecera. Se acepta como limitación que conocer el ID basta para identificarse ante el consumidor que adopte el contrato.

## 10. Integración con Metadata y Streaming (D19–D20)

La decisión externa propone que Metadata guarde `propietario_id` inmutable y una copia `autor` consultada a Users al subir un video; Users no modifica Metadata ni Streaming. En el checkout revisado no existe Metadata API/HTTP/MongoDB integrada, por lo que **no hay consumidor con quien validar D19**.

Users asigna la cuota fija; Metadata mide bytes y Streaming aplica el límite. Siguen sin acordarse: el significado de `bytes=N` en multipart (el `Content-Length` incluye framing), cuerpos sin longitud o chunked, y la reserva/liberación idempotente de cuota ante fallo, transcodificación o eliminación. Users no implementa enforcement ni altera otros componentes. Tampoco se reutiliza la caché positiva de identidad de D18 (30 s) para el snapshot de nombre de D19 sin aprobación explícita.

## 11. Observabilidad (D21)

D21 define métricas de texto Prometheus en `/metrics` y trazas OTLP HTTP opcionales con muestreo predeterminado del 10 %. La implementación actual expone métricas mediante un colector Prometheus manual. **Eso no cumple por sí solo el requisito transversal de OpenTelemetry del PDF.** No hay SDK OTel declarado ni autorizado; su integración y verificación quedan pendientes y no se modifican el collector ni Platform desde esta feature.

## 12. V2 y estructura de entrega (D22–D23)

- **D22:** V2 define activo–pasivo con envío ordenado de frames, standby con disco propio, promoción manual y RPO potencialmente mayor que cero. **V2 queda diferido** hasta completar V1. En V1 solo existe `IReplicator`/`NullReplicator`; no hay protocolo ni endpoints de replicación.
- **D23:** `users-api/`, C++17, CMake, MSVC/Windows y GCC/Linux, `include/users`, `src`, `tests`, `third_party` y GoogleTest. Las APIs de sistema operativo se aíslan tras interfaces inyectables (`IClock`, `IIdGenerator`, `IFileSystem`, `IMetrics`, `IReplicator`).
- GoogleTest se obtiene por FetchContent; la descarga local tuvo autorización explícita limitada a esa dependencia de pruebas.
- El 90 % de cobertura y Playwright o equivalente son requisitos de V2.0; no se imponen como condición de este checkpoint V1.

## 13. Criterios de aceptación

1. **Registro:** una solicitud válida crea un usuario consultable con los siete campos del modelo.
2. **Duplicidad:** registrar un correo vivo devuelve `409` sin crear un segundo usuario, incluso en concurrencia.
3. **Actualización:** un PUT válido se refleja en consultas posteriores sin crear identidad adicional; un PUT idéntico no incrementa `version`.
4. **Inexistencia:** consultar o actualizar un ID inexistente devuelve `404` sin modificar el almacenamiento.
5. **Validación:** entradas inválidas se rechazan sin cambios persistentes.
6. **Persistencia:** tras reinicio controlado, los usuarios creados y actualizados siguen consultables.
7. **Versiones:** las consultas muestran la versión vigente, no versiones históricas.
8. **Recuperación:** una cola final incompleta o con CRC inválido se trunca; corrupción interior impide arrancar.
9. **Índice:** el índice reconstruido se valida antes de habilitar el servicio; una reconstrucción interrumpida no se acepta como válida.
10. **Concurrencia:** lectores y escritores concurrentes no producen duplicados ni estados inconsistentes.
11. **Eliminación:** DELETE responde `204`, las consultas posteriores devuelven `404`, el correo queda libre y el ID no se reutiliza.
12. **REST:** las pruebas de integración del componente cubren registro, consulta, actualización, eliminación y errores.
13. **Método no permitido:** `405 method_not_allowed` con cierre de conexión cuando hay cuerpo.
14. **OpenTelemetry:** pendiente; no verificable sin SDK/exportador autorizado.
15. **Cobertura ≥90 %:** pendiente; requiere toolchain con cobertura (GCC/Clang).
16. **Pruebas funcionales del sistema:** pendientes; corresponden al pipeline global.

## 14. Dependencias y cuestiones abiertas

1. Contrato de `bytes=N` en multipart, cuerpos sin longitud y reserva/liberación de cuota (D19–D20), con Metadata y Streaming.
2. Mecanismo receptor y SDK de OpenTelemetry (D21).
3. Validación en Linux/GCC y con ThreadSanitizer.
4. Informe de cobertura unitaria (requisito V2.0).
5. CI del componente e integración con el pipeline global.
6. Pruebas funcionales integradas con frontend.

Estas cuestiones no se resuelven por inferencia en código y no bloquean el alcance V1 ya implementado.
