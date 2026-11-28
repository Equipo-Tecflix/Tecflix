# Users API — baseline V1

> **Estado documental:** registro del alcance de Users API V1 conforme a las decisiones D1–D23 autorizadas explícitamente por el usuario. Esto no declara aprobados como documentos completos `spec/features/001-users-api/spec.md`, `plan.md` o `tasks.md`, ni sustituye el PDF oficial. Este archivo es la sección local prevista para una futura integración; no se modifica el `SPEC.md` raíz.
>
> **Estado de implementación:** build Windows/MSVC correcto y CTest **26/26** ejecutados en esta sesión, más el benchmark de arranque ejecutado por separado. No se han verificado Linux/GCC, ThreadSanitizer, cobertura ≥90%, Playwright/pruebas funcionales integradas ni cumplimiento OpenTelemetry. La evidencia no equivale a aceptación completa de V1.

## 1. Requisitos oficiales y alcance

El PDF oficial exige para Users API un REST API en C++ con registro, actualización y consulta; usuarios en archivo binario y búsquedas aceleradas mediante árbol B en disco (p. 2). La descripción general del PDF también enumera eliminar (p. 1); el usuario resolvió esa ambigüedad aprobando D16. El PDF exige además que todos los componentes usen OpenTelemetry para generar trazas y métricas (p. 3).

V1 comprende registro, consulta individual y por correo exacto, actualización de reemplazo completo y eliminación lógica; un único escritor por directorio; `users.dat` como fuente de verdad; un B-tree clásico real en disco; recuperación completa del índice antes de escuchar HTTP; y las rutas D17. No incluye credenciales, sesiones, autorización de videos, enforcement de cuota, integración de Metadata/Streaming ni replicación V2.

Las decisiones D1–D23 son instrucciones autorizadas para esta implementación. El estado de aprobación de cada documento de feature se evalúa por separado.

## 2. Modelo y persistencia (D1–D16)

### D1–D4: identidad, registro y versiones

- El ID es opaco, generado por el servidor, inmutable y nunca reutilizado: texto `u_` seguido de 32 dígitos hexadecimales minúsculos; en disco se almacena como 16 bytes.
- El usuario tiene exactamente `id`, `email`, `nombre`, `cuota_bytes`, `fecha_registro`, `actualizado_en` y `version`.
- `email` es ASCII, de hasta 254 bytes, se guarda en minúsculas, contiene un único `@` con texto a ambos lados y no contiene espacios.
- `nombre` es UTF-8, de 1–100 bytes, sin controles; se recortan espacios iniciales/finales.
- `cuota_bytes` se fija al crear desde `TECFLIX_USER_QUOTA_BYTES` (2 GiB por defecto) y no se actualiza mediante PUT. Users la asigna; no mide consumo ni impide subidas.
- Las fechas son segundos Unix UTC en disco y cadenas ISO 8601 UTC en JSON. `version` empieza en 1 y aumenta ante un cambio efectivo. Un PUT idéntico es no-op para conservar la idempotencia D18.
- `users.dat` es la única fuente de verdad y es append-only; no se implementa compactación en V1. El índice y el mapa de correos son derivados.
- Cada actualización almacena un snapshot completo, no un delta. La eliminación añade tombstone.

### D5: formato físico de `users.dat`

La cabecera ocupa 16 bytes: magic `TFXU`, versión física `u16=1` little-endian y 10 bytes reservados en cero. Le siguen frames contiguos, con serialización explícita byte a byte little-endian; no se vuelcan structs de C++.

| Campo | Tamaño | Contenido |
|---|---:|---|
| magic | 4 | `TFXF` |
| seq | 8 | secuencia que empieza en 1 y aumenta de uno en uno |
| op | 1 | 1 crear, 2 actualizar, 3 eliminar |
| schema_version | 2 | 1 |
| key | 16 | ID binario |
| payload_len | 4 | máximo 1024 |
| payload | variable | create/update: version u32, fechas i64, cuota u64, longitudes y textos; delete: fecha i64 |
| crc32 | 4 | CRC-32 IEEE (`0xEDB88320`) de los bytes previos del frame |

El frame se construye en memoria y se pasa a una sola operación de escritura. El CRC detecta corrupción accidental; no es autenticación.

### D6–D9: B-tree en disco

- Se usa B-tree clásico de grado mínimo `t=63`: hasta 125 claves por nodo, claves también en nodos internos y split al descender. Cada entrada es `(ID de 16 bytes, offset u64 al frame vigente)`.
- `users.idx` usa páginas fijas de 4096 bytes. Cada nodo tiene cabecera de 32 bytes, arrays de 125 claves de 16 bytes, 125 offsets de 8 bytes y 126 hijos de 8 bytes; el resto queda en cero. Cada página lleva CRC-32.
- La página 0 contiene magic `TFXI`, versión, tamaño, raíz, total de páginas y secuencia informativa del último frame indexado.
- El B-tree tiene caché LRU write-through, capacidad por `TECFLIX_USERS_PAGE_CACHE` (256 por defecto).
- “In-place” aplica solo a páginas completas del índice en su offset posicional. Los frames de `users.dat` nunca se modifican salvo truncar una cola final según D13.

### D10–D16: commit, recuperación, concurrencia y delete

- Una escritura valida la solicitud, toma el lock exclusivo, comprueba existencia/unicidad, añade el frame al final de `users.dat` y sincroniza el archivo. El commit ocurre cuando frame y sync terminan correctamente; después se actualizan B-tree y mapa de correos.
- Windows usa `FlushFileBuffers`; Linux usa `fsync` en cada escritura y sincroniza el directorio al crear `users.dat`. El sync está activo por defecto. En ejecución normal `TECFLIX_USERS_FSYNC=0` se rechaza; las pruebas pueden desactivarlo mediante inyección.
- Si append o sync falla, se intenta truncar al último offset confirmado, no se reintenta el sync y el proceso queda degradado: lecturas continúan y escrituras devuelven 503. Si el B-tree falla después del commit del frame, el proceso termina; al reiniciar, el índice se reconstruye desde datos.
- En **cada inicio** se adquiere el lock de proceso, se valida la cabecera y se recorren secuencias/frames/CRC de `users.dat`; se reconstruye un índice nuevo en `users.idx.tmp`, se valida y se reemplaza atómicamente `users.idx`. No hay WAL separado ni replay de WAL.
- D13 repara solo una cola final incompleta o con CRC incorrecto exactamente al final, truncándola al último frame válido. CRC/magic inválidos interiores, longitudes mayores a 1024, secuencias no contiguas e incoherencias lógicas impiden arrancar; no hay resincronización.

**Frontera no resuelta por D13:** si el `payload_len` de un frame final se corrompe a un valor mayor que 1024, el caso encaja a la vez en «cola incompleta» (el fin declarado supera el archivo) y en «corrupción interior» (`payload_len` mayor que 1024). La implementación actual falla cerrado y no arranca; no se cambia sin resolución humana.
- `users.lock` usa `LockFileEx` en Windows o `flock` en Linux. Dentro del proceso, escrituras usan `shared_mutex` exclusivo y consultas compartido.
- DELETE añade tombstone. En ejecución el B-tree apunta a ese frame y GET devuelve 404; el correo queda libre, el ID no se reutiliza y la reconstrucción no copia IDs eliminados al índice.

## 3. REST, identificación y cuota (D17–D20)

### D17: contrato local

Puerto predeterminado 8082 (`TECFLIX_USERS_PORT`). JSON UTF-8 con `Content-Type: application/json`; máximo 8 KiB. Las respuestas de usuario contienen exactamente los siete campos del modelo.

| Método y ruta | Cuerpo | Éxito | Errores principales |
|---|---|---|---|
| `POST /users` | `{email,nombre}` | 201, usuario y `Location: /users/{id}` | 400, 409 `email_taken`, 413, 415, 503 |
| `GET /users/{id}` | — | 200 | 400 `invalid_id`, 404, 503 |
| `GET /users?email=<email>` | — | 200, búsqueda exacta sin listado | 400, 404, 503 |
| `PUT /users/{id}` | `{email,nombre}`, ambos obligatorios | 200, usuario actualizado | 400, 404, 409 `email_taken`, 413, 415, 503 |
| `DELETE /users/{id}` | — | 204 | 400, 404, 503 |
| `GET /health` | — | 200 listo | 503 si no está listo |
| `GET /metrics` | — | 200, texto Prometheus | — |

Error uniforme: `{"error":{"code":"...","message":"..."}}`. Campos desconocidos, incluyendo `id` o `cuota_bytes` enviados por el cliente, se rechazan. CORS usa `TECFLIX_USERS_CORS_ORIGIN` (por defecto `*`), métodos GET/POST/PUT/DELETE/OPTIONS y cabeceras Authorization/Content-Type.

Un método no permitido para una ruta conocida responde HTTP 405 con código estable `method_not_allowed` y el mismo formato de error. Como el rechazo ocurre antes de que cpp-httplib lea el cuerpo, la respuesta incluye `Connection: close` y omite `Keep-Alive`: así los bytes no leídos no se interpretan como la siguiente solicitud en una conexión reutilizada. La prueba API envía `PATCH /health` con cuerpo mayor que el búfer de recepción, verifica status, código, cierre de conexión y que la siguiente solicitud se atiende en una conexión nueva.

**Resolución explícita D12/D17:** el usuario aprobó listener cerrado durante recovery; D12 prevalece. `repository.start()` valida y reconstruye antes de que el proceso cree y escuche el servidor HTTP. Por ello no hay un endpoint de red que pueda responder 503 durante ese intervalo; el comentario en `src/main.cpp` conserva esta limitación. El 503 de health aplica cuando ya escucha pero el repositorio no está listo.

### D18: identificación, no autenticación

Users no almacena contraseñas, no emite tokens y no autentica ni autoriza. El login interino consulta por correo y obtiene el ID. Otros componentes pueden reenviar `Authorization: Bearer <id>`; Users no lee esa cabecera. Se acepta como limitación que conocer el ID basta para identificarse ante el consumidor que adopte el contrato. GET y PUT admiten reintento; PUT idéntico es no-op. DELETE repetido puede producir 404. POST no se reintenta a ciegas: el cliente consulta por email antes de decidir si repite.

### D19–D20: integración externa pendiente

La decisión externa propone que Metadata guarde `propietario_id` inmutable y una copia `autor` del nombre consultado a Users al subir un video; Users no modifica Metadata ni Streaming. En el checkout revisado no existe Metadata API/HTTP/MongoDB y las ramas externas no están integradas, así que no hay consumidor con quien validar D19.

Users asigna la cuota fija; Metadata mide bytes y Streaming aplica el límite. La evidencia de revisión señala que el handler de Streaming consulta antes de leer/contar el archivo: en multipart `Content-Length` incluye framing y no equivale al tamaño del archivo. Tampoco están definidos cuerpos sin `Content-Length`/chunked, reserva/liberación idempotente ni liberación ante fallo de transferencia, transcodificación o eliminación. No se implementa enforcement en Users ni se alteran otros componentes. Como propuesta para responsables, conservar `Content-Length` declarado del cuerpo HTTP con su significado literal; esto no constituye una decisión coordinada para multipart o longitud desconocida.

D18 permite cache positivo de identidad hasta 30 s. No se debe reutilizar esa caché de autorización para obtener el nombre del snapshot D19, salvo aprobación explícita de tolerancia a nombres obsoletos.

## 4. Observabilidad (D21)

D21 define métricas de texto Prometheus en `/metrics` y trazas OTLP HTTP opcionales con muestreo predeterminado del 10%. La implementación actual expone las métricas D21 mediante un colector Prometheus manual. **Eso por sí solo no cumple el requisito transversal del PDF de OpenTelemetry para generar métricas y trazas.** No hay SDK OTel disponible/declarado en este componente y no se añade ni descarga uno sin autorización adicional. La integración OTel SDK/exportada a Prometheus, OTLP traces y verificación de recepción quedan bloqueadas; no se modifican el collector ni Platform.

## 5. V2 y estructura de entrega (D22–D23)

- D22 define para V2 activo–pasivo con envío ordenado de frames, standby con disco propio, promoción manual y RPO potencialmente mayor que cero. **V2 queda diferido** hasta completar V1 y coordinar con la persona responsable de Streaming. En V1 solo existe `IReplicator`/`NullReplicator`; no hay protocolo de replicación ni endpoints internos.
- D23 fija `users-api/`, C++17, CMake, MSVC/Windows y GCC/Linux, `include/users`, `src`, `tests`, `third_party`, y GoogleTest. Las APIs de sistema operativo se aíslan tras interfaces inyectables. `IClock`, `IIdGenerator`, `IFileSystem`, `IMetrics` e `IReplicator` están definidos; `NullReplicator` sirve a V1.
- GoogleTest se obtiene por FetchContent del CMake del componente; la descarga local anterior tuvo autorización explícita limitada a GoogleTest para pruebas. No se añade dependencia OTel.
- El PDF exige 90% de cobertura y Playwright o equivalente como requisitos V2. No hay informe de cobertura ni workflow en este checkpoint; tampoco existe aquí el path `functional-tests/users.spec.js`. No se crean workflows ni se añaden dependencias funcionales en esta fase.

### Evidencia y pendientes de validación

En Windows/MSVC, esta sesión compiló el ejecutable y la suite y ejecutó CTest **26/26**, más el benchmark de arranque (omitido por defecto; se activa con `TECFLIX_USERS_BENCH=1`). La suite cubre:

- B-tree: 100 000 operaciones aleatorias (50 000 inserciones y 50 000 reasignaciones) contra `std::map`, validación de orden, mínimos/máximos por nodo y profundidad uniforme, y reapertura del archivo con la misma correspondencia; split en el límite 125/126.
- Recuperación: truncado del último frame en cada longitud posible; CRC final inválida reparada frente a CRC interior que impide arrancar; hueco de secuencia; incoherencia lógica (clave viva duplicada, correo duplicado, actualización y eliminación de claves inexistentes); reconstrucción doble idéntica; arranque y recuperación con directorio de datos vacío.
- Fallos inyectados: append, `fsync` sin reintento y escritura de página; degradación con lecturas disponibles y escrituras 503; fallo fatal del índice tras commit reproducido al reiniciar.
- Concurrencia: 24 registros simultáneos del mismo correo producen un único éxito; lectores concurrentes con escrituras y caché de capacidad 1; segundo proceso rechazado.
- REST: registro, consultas por ID y correo, actualización idempotente, eliminación, 400/404/409/413/415/503, 405 con cierre de conexión y regresión keep-alive, preflight CORS y `Location`.

Medición de arranque (reconstrucción completa del índice, Windows/MSVC, `users.dat` con solo operaciones de creación):

| Usuarios | Tamaño de `users.dat` | Arranque (Debug) | Arranque (Release) |
|---:|---:|---:|---:|
| 10 000 | 1 108 906 B | 1,51 s | 0,55 s |
| 100 000 | 11 188 906 B | 15,65 s | 4,85 s |

El resultado de 100 000 usuarios (4,85 s en Release) queda holgadamente por debajo del umbral de 30 s que D12 fija para revisar el diseño de reconstrucción. Es una medición de esta máquina, no de CI.

No hay evidencia de compilación Linux/GCC, ThreadSanitizer, cobertura ≥90% (por limitaciones del entorno Windows local sin WSL/GCC/Clang y sin herramientas de cobertura preinstaladas), trazas/métricas OpenTelemetry recibidas, Playwright/pruebas funcionales integradas ni integración real con Metadata/Streaming.

Estos resultados son evidencia del checkpoint, no aprobación integral de V1 ni de los tres documentos de feature.
