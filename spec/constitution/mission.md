# Tecflix — Misión y principios

## Propósito

Tecflix es un proyecto académico cuyo objetivo general oficial es diseñar e implementar un sistema de streaming de video. El proyecto busca que el equipo investigue cómo funcionan estos sistemas, implemente componentes básicos, aplique la arquitectura propuesta y utilice orientación a objetos en el diseño y la implementación.

## Problema y alcance del sistema

Tecflix debe permitir que sus usuarios administren y reproduzcan videos mediante una aplicación web y varios servicios especializados. El sistema integra:

1. **Aplicación web:** permite a los usuarios registrarse/autenticarse, administrar videos, modificar metadata, gestionar acceso público/privado y reproducir videos. Debe mostrar videos propios y públicos, permitir ordenarlos por título, autor y fecha de carga, y paginar los resultados.
2. **API de usuarios:** gestiona usuarios mediante operaciones básicas de registro, actualización y consulta. El PDF exige C++, almacenamiento de usuarios en un archivo binario e indexación de búsquedas mediante un árbol B en disco. La eliminación aparece en la descripción general, pero no en la descripción específica del API; queda pendiente aclarar su alcance.
3. **API de metadata:** gestiona datos de videos como autor, duración, fecha de carga, tema, título y etiquetas. El PDF establece C++ y MongoDB para este componente, y asigna a Metadata API el ordenamiento de videos.
4. **API de streaming:** la descripción general indica que retorna frames de video a la aplicación web. La descripción específica indica que recibe peticiones del reproductor para retornar ciertos bloques del video en determinado formato y que transcodifica videos subidos mediante FFmpeg. Debe ser compatible con reproductores abiertos como Shaka o Dash.js. Las formulaciones de frames y bloques se conservan sin asumir que sean equivalentes en implementación.
5. **Dashboard:** permite a administradores consultar errores, salud, desempeño y estadísticas generales del sistema.

El PDF requiere además cuota fija de almacenamiento por usuario y rechazo de nuevas subidas cuando se alcanza. No asigna a un componente la responsabilidad de almacenar la cuota, calcular consumo o hacer cumplir el límite.

El alcance debe considerarse integrado: los componentes deben colaborar para ofrecer los flujos del sistema. La descripción de componentes aislados no demuestra que la integración esté terminada.

## Principios

### Requisitos y decisiones

- **Normativo:** el PDF es la fuente de autoridad para los requisitos académicos y funcionales.
- El código es evidencia del estado de implementación, no evidencia suficiente de que un requisito completo se cumpla.
- README, comentarios, planes y especificaciones de features pueden registrar propuestas o decisiones de un componente; no reemplazan el PDF ni se convierten automáticamente en reglas globales.
- Las especificaciones deben separar requisitos oficiales, estado verificado, propuestas y decisiones pendientes.

### Ingeniería e integración

- **Objetivo oficial:** aplicar orientación a objetos al diseñar e implementar.
- **Interpretación propuesta:** definir límites y contratos entre componentes antes de depender de ellos, y validar flujos integrados en lugar de presumir compatibilidad.
- Los detalles que el PDF deja al criterio del equipo deben documentarse como decisiones, no presentarse como requisitos docentes.
- Ninguna feature debe imponer tecnologías o contratos internos a otro componente sin coordinación.

### Desarrollo spec-driven

El PDF exige metodología spec-driven development y un `SPEC.md` en la raíz que sirva de entrada a los agentes de IA. Se propone usar la documentación de `spec/` como contenido organizado por constitución y features, y que el `SPEC.md` raíz sirva de punto de entrada a esa documentación, sin duplicarla. La estructura y el alcance exactos requieren aprobación del equipo.

### Restricciones académicas y operativas

- El trabajo es de un grupo de cuatro personas; Git y GitHub son obligatorios.
- V1.0 y V2.0 deben representarse mediante ramas o tags separados.
- El código representa el 80% de la nota del proyecto; la rúbrica distribuye puntos entre componentes y entregables técnicos.
- Si los componentes no están integrados, el PDF advierte que la calificación total del proyecto puede ser cero.
- Los integrantes deben poder explicar componentes y decisiones de diseño.
- Se permite AI para el trabajo técnico, pero el equipo debe entender y justificar el código generado.
- El paper de V2.0 debe redactarse sin ayuda de AI; esta restricción se aplica al paper, no se interpreta como prohibición de usar AI en el desarrollo técnico.

## Criterio de pertenencia al proyecto

**Interpretación propuesta, no requisito textual del PDF:** una propuesta pertenece a Tecflix si contribuye a un requisito oficial o a un contrato de integración necesario para cumplirlo, y respeta las tecnologías y límites definidos para los componentes. Las mejoras elegidas por el equipo deben declararse como decisiones o propuestas; no deben alterar requisitos de otros componentes unilateralmente.
