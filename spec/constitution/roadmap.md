# Tecflix — Roadmap por versiones

Este roadmap recoge las versiones y dependencias del PDF. No asigna fechas ni declara funcionalidades implementadas. Las ramas o tags concretos y su convención de nombres deben acordarse por el equipo.

## V1.0 — Sistema base integrado

### Objetivo

Implementar los componentes básicos del sistema de streaming y conseguir que funcionen en conjunto.

### Alcance oficial

- **Aplicación web:** ReactJS y TypeScript; registro/autenticación; gestión de videos, metadata, acceso público/privado y reproducción; listado de videos propios y públicos con ordenamiento y paginación.
- **Users API:** C++ REST; registro, actualización y consulta; archivo binario y árbol B en disco.
- **Metadata API:** C++ y MongoDB para metadata de videos; realiza el ordenamiento de videos solicitado por la aplicación web.
- **Streaming API:** C++; la descripción general indica que retorna frames de video a la aplicación web y la descripción específica indica que retorna ciertos bloques del video en determinado formato; transcodifica con FFmpeg y es compatible con Shaka, Dash.js o reproductor abierto equivalente. No se decide protocolo ni mecanismo de transmisión.
- **Dashboard y observabilidad:** visualización de errores, salud, desempeño y estadísticas; OpenTelemetry en todos los componentes.
- **Cuota:** cada usuario tiene una cuota fija y no se permiten nuevas subidas al alcanzarla.
- **Integración:** componentes conectados para los flujos de usuario del sistema.

### Dependencias lógicas

1. Acordar identidad, contratos y responsabilidades compartidas entre componentes.
2. Implementar componentes conforme a sus requisitos y tecnologías oficiales.
3. Conectar registro, gestión, almacenamiento/metadata, autorización y reproducción según contratos aprobados.
4. Integrar trazas y métricas OpenTelemetry y el Dashboard.
5. Verificar flujos completos entre componentes; la compilación individual no demuestra integración.

El PDF no define el orden exacto de desarrollo ni asigna la cuota a un componente. Estos puntos requieren coordinación.

## V2.0 — Redundancia, performance y validación

### Objetivo

Eliminar single points of failure de los APIs y mejorar el rendimiento con mediciones, CI y pruebas funcionales/de carga.

### Alcance oficial

- **Redundancia:** todos los APIs se despliegan en dos máquinas separadas; la aplicación web queda excluida.
- **Eliminar single points of failure:** la redundancia debe atender el requisito del sistema, no solo un componente.
- **Performance:** identificar e implementar al menos cinco oportunidades de optimización.
- **Load/stress testing:** pruebas con usuarios concurrentes que determinen límites y cuándo se degrada o rechaza solicitudes.
- **Comparación:** medir un servidor frente a dos servidores y documentar cómo se establecieron los límites.
- **CI:** GitHub pipelines compilan y empaquetan todos los componentes.
- **Ejecutables:** durante la revisión, se descargan desde GitHub y se ejecutan en las máquinas requeridas.
- **Pruebas unitarias:** cada componente alcanza 90% de cobertura.
- **Pruebas funcionales:** Playwright o herramienta equivalente, integradas al pipeline.

### Dependencias lógicas

1. V1 debe proporcionar componentes integrados que puedan medirse como línea base.
2. El Dashboard/observabilidad debe permitir analizar desempeño antes y después.
3. Acordar topología y responsabilidades para redundancia de todos los APIs.
4. Identificar y medir línea base antes de optimizar; realizar al menos cinco mejoras y comparar resultados.
5. Diseñar pruebas de carga con usuarios concurrentes y ejecutar los casos de uno y dos servidores.
6. Integrar compilación, empaquetado, cobertura, disponibilidad de ejecutables en GitHub y pruebas funcionales en GitHub pipelines.
7. Documentar decisiones, límites, método y resultados para el paper de V2.

El PDF no determina algoritmos de replicación, proveedor de balanceo, topología específica, umbrales de rendimiento ni herramientas concretas de carga. Son decisiones del equipo.

## Versionado

El PDF exige que V1.0 y V2.0 estén representadas mediante tags o ramas separadas. Si usar tags o ramas, nombres y política de mantenimiento están pendientes de acuerdo del equipo.
