# Tecflix — Arquitectura y stack

## Autoridad y clasificación

- **Requisito oficial:** tecnología o comportamiento establecido por el PDF.
- **Decisión confirmada:** selección documentada y aprobada por el equipo.
- **Propuesta de feature:** diseño descrito para un componente, pendiente de coordinación si afecta a otros.
- **Pendiente:** información no establecida en las fuentes disponibles.

No se registran aquí versiones de lenguajes, frameworks o bibliotecas si el PDF no las especifica. Que una tecnología aparezca en una propuesta de feature no la convierte en decisión global.

## Arquitectura y responsabilidades

### Aplicación web

- **Oficial:** ReactJS con TypeScript.
- Permite registro/autenticación, administración de videos, metadata, acceso público/privado y reproducción.
- Presenta videos propios y públicos; permite ordenar los resultados por título, autor y fecha de carga, con paginación.
- El ordenamiento es realizado por Metadata API; la aplicación web presenta los resultados y permite solicitar su ordenamiento conforme al contrato por acordar.
- **Pendiente:** bibliotecas, framework de pruebas y contratos exactos con APIs.

### Users API

- **Oficial:** REST API en C++; registro, actualización y consulta de usuarios; usuarios en archivo binario; búsquedas aceleradas mediante árbol B en disco.
- **Pendiente:** la eliminación aparece en la descripción general de componentes pero no en la descripción específica del API.
- **Propuesta particular de la feature Users API, aún no norma global:** WAL de redo, archivo append-only, B-tree persistente, escritor lógico único y reconstrucción del índice al iniciar. No se aplica a Metadata API ni a otros componentes sin decisión explícita.
- **Pendiente:** campos de usuario, identidad, contrato HTTP, autenticación y detalles de persistencia.

### Metadata API

- **Oficial:** API en C++ que administra metadata de videos; los datos se almacenan en MongoDB.
- **Oficial:** el ordenamiento de videos de la aplicación web se realiza mediante Metadata API.
- **Pendiente:** contrato con Users API, esquema de documentos, consultas y tecnología concreta de acceso a MongoDB.

### Streaming API

- **Oficial, descripción general:** API que retorna frames de video a la aplicación web.
- **Oficial, descripción específica:** API en C++ que recibe peticiones del reproductor para retornar ciertos bloques del video en determinado formato; también transcodifica videos subidos con FFmpeg.
- Debe ser compatible con reproductores abiertos como Shaka o Dash.js.
- Las expresiones “frames de video” y “bloques del video” se conservan como aparecen en el PDF; no se asume que sean equivalentes en implementación.
- **Pendiente:** protocolo o mecanismo de transmisión, formatos concretos, bibliotecas HTTP y contratos con metadata/usuarios.
- Las propuestas técnicas existentes para esta feature —por ejemplo, MPEG-DASH, Nginx, endpoints o clases específicas— no se elevan a decisiones globales sin aprobación del equipo.

### Dashboard y observabilidad

- **Oficial:** todos los componentes usan OpenTelemetry para generar traces y métricas.
- El Dashboard debe permitir a administradores consultar errores, salud, desempeño y estadísticas generales.
- El PDF menciona Aspire, Prometheus o similares como consumidores posibles; no confirma uno.
- **Pendiente:** consumidor/exportador, diseño del dashboard, señales concretas, atributos y mecanismos de correlación.

## Persistencia y cuota

- **Users API — oficial:** archivo binario para usuarios y árbol B en disco.
- **Metadata API — oficial:** MongoDB para datos de metadata de videos.
- No se debe inferir que MongoDB almacene usuarios ni extender el diseño binario/B-tree de Users API a metadata.
- **Streaming API:** el PDF requiere recibir y transcodificar videos, pero no especifica el backend de almacenamiento ni el formato de persistencia.
- **Cuota — oficial:** cuota fija por usuario; al alcanzarse, nuevas subidas no se permiten.
- **Pendiente:** qué componente guarda la cuota, calcula consumo, consulta el dato y rechaza la subida.

## Interfaces y contratos

Los contratos entre la aplicación web, Users API, Metadata API, Streaming API y Dashboard deben acordarse entre responsables. Las fuentes disponibles no fijan rutas, formatos de mensajes, identidad común, autenticación, permisos o política de errores globales.

## Calidad, pruebas y CI/CD

- **V2 oficial:** GitHub pipelines compilan y empaquetan todos los componentes.
- **V2 oficial:** durante la revisión, los ejecutables se descargan desde GitHub y se ejecutan en las máquinas requeridas. Este requisito es adicional a compilar y empaquetar los componentes.
- **V2 oficial:** todos los componentes tienen pruebas unitarias con cobertura del 90%.
- **V2 oficial:** se implementan pruebas funcionales con Playwright o equivalente y se integran en CI.
- La rúbrica también evalúa load-test y redundancia en V2.
- **Pendiente:** framework de pruebas unitarias, herramientas de cobertura, formato de artefactos, plataforma de ejecución y organización de workflows.
- Las pruebas unitarias, de integración, recuperación, concurrencia y funcionales validan aspectos distintos; ninguna sustituye automáticamente a las demás.

## Restricciones y decisiones pendientes

- No elegir bibliotecas, versiones, frameworks REST, protocolos, herramientas de build o exportadores sin evidencia de decisión del equipo.
- No extender propuestas de Users API o Streaming API a otros componentes.
- La redundancia V2 aplica a los APIs en dos máquinas separadas; la aplicación web está expresamente excluida.
- **Pendiente transversal:** estrategia para eliminar SPOFs, propiedad de datos y consistencia entre nodos, topología, failover y despliegue.
