# Instrucciones para agentes — Tecflix

> Propuesta operativa para revisión humana. No sustituye los requisitos ni constituye autorización para ampliar una tarea.

## 1. Propósito y alcance

Estas instrucciones describen cómo deben trabajar los agentes de IA en el repositorio Tecflix. No son una especificación del producto ni amplían el alcance autorizado por el usuario.

Antes de actuar:

- Lee las instrucciones aplicables y la documentación pertinente al componente.
- Comprueba la rama, el estado de Git y los cambios preexistentes.
- Identifica el resultado solicitado, su alcance y sus criterios de aceptación.
- No asumas que una carpeta, documento o instrucción está vigente solo porque existe.

## 2. Autoridad documental y conflictos

Las fuentes cumplen funciones distintas:

- `docs/requirements/Proyecto - Tecflix.pdf` es el **PDF oficial y fuente primaria** de los requisitos académicos y funcionales.
- `SPEC.md` es un documento derivado y provisional para orientar a los agentes; resume requisitos, pero no sustituye al PDF ni demuestra que estén implementados.
- `spec/constitution/` documenta misión, principios, stack y roadmap.
- `spec/features/<feature>/spec.md` describe el alcance funcional de una feature.
- `plan.md` describe una propuesta de implementación; no añade requisitos funcionales por sí solo.
- `tasks.md` organiza trabajo y dependencias; una tarea marcada como completa no prueba por sí sola que el comportamiento esté implementado y verificado.
- El código y las pruebas evidencian el estado de implementación, pero no aprueban requisitos ni decisiones arquitectónicas.

Antes de tomar decisiones de diseño o implementación, consulta los apartados pertinentes del PDF oficial en `docs/requirements/Proyecto - Tecflix.pdf`. Usa `SPEC.md` y la documentación de `spec/` como material derivado para orientar la consulta, no como sustitutos de la fuente primaria.

Distingue entre **requisitos oficiales** del PDF, **decisiones aprobadas** con evidencia explícita y **propuestas técnicas** o aspectos pendientes. La existencia de un documento no demuestra su aprobación.

No uses esta relación como una jerarquía que permita resolver contradicciones unilateralmente. Si el PDF, `SPEC.md`, la constitución o una especificación aprobada parecen entrar en conflicto:

1. Identifica y documenta las fuentes y afirmaciones en conflicto.
2. Explica el impacto en la tarea.
3. No elijas una interpretación mediante suposiciones ni cambies una fuente normativa.
4. Solicita resolución humana y detén el trabajo que dependa de esa decisión.

Distingue siempre entre requisitos oficiales, decisiones aprobadas, propuestas técnicas, aspectos pendientes y comportamiento verificado.

## 3. Estado y aprobación de documentos

Determina el estado de cada documento y decisión por separado. No deduzcas que una feature completa está aprobada por el estado de uno de sus archivos.

La aprobación debe sustentarse en evidencia verificable, como:

- Una autorización o aprobación humana explícita y accesible al agente.
- Un estado de aprobación registrado en la documentación del proyecto.
- Otro registro verificable de aprobación reconocido por el equipo.

La mera existencia de un archivo no demuestra que esté aprobado. La ausencia de objeciones tampoco constituye aprobación.

Los estados propuestos son:

- **Borrador:** contenido de trabajo que todavía no se ha presentado para aprobación.
- **En revisión:** contenido presentado, pero sin aprobación explícita.
- **Aprobado:** contenido o decisión aprobado explícitamente por las personas responsables.
- **Obsoleto o reemplazado:** contenido que ya no es vigente; identifica, si se conoce, qué versión o decisión lo reemplaza.

Evalúa de manera independiente:

- `spec.md`: aprobación de requisitos y criterios funcionales.
- `plan.md`: aprobación del enfoque técnico y sus decisiones.
- `tasks.md`: aprobación del desglose, dependencias y secuencia de trabajo.
- **Decisiones arquitectónicas particulares:** aprobación de cada decisión relevante, aunque aparezca en un documento aprobado.

La aprobación de un documento no implica la aprobación automática de los demás documentos de la feature. La aprobación de `tasks.md` no implica necesariamente la aprobación de todas las decisiones arquitectónicas de `plan.md`.

En particular, aceptar `tasks.md` como base para implementar Users API no resuelve automáticamente sus decisiones arquitectónicas o contractuales pendientes.

Si el agente no puede acceder a evidencia suficiente para verificar una aprobación, debe indicar que no puede verificar el estado. Debe consultar cuando esa incertidumbre afecte la tarea. No añadas etiquetas, inventes estados, cambies aprobaciones ni actualices retroactivamente documentos existentes sin autorización.

## 4. Loop Engineering

Trabaja mediante un ciclo iterativo de siete etapas:

1. **Contextualizar:** inspecciona el estado del repositorio, los cambios preexistentes y la documentación pertinente.
2. **Especificar:** identifica el resultado solicitado, alcance, criterios de aceptación y fuentes aplicables.
3. **Planificar:** determina cambios mínimos, dependencias, riesgos y estrategia de validación.
4. **Ejecutar:** realiza cambios pequeños y limitados al alcance autorizado.
5. **Validar:** ejecuta las comprobaciones pertinentes disponibles y autorizadas.
6. **Revisar:** contrasta resultados con requisitos y criterios, e inspecciona el diff y el estado de Git.
7. **Aprender:** comunica hallazgos, errores recurrentes y necesidades documentales; no modifiques documentos normativos fuera del alcance autorizado.

### Línea base y resultados de validación

Cuando sea posible y pertinente, registra el estado inicial de las validaciones relevantes antes de modificar el código: qué comprobación se ejecutó y si pasó, falló o no pudo ejecutarse. No ejecutes pruebas que requieran instalaciones o cambios no autorizados.

Al validar después de los cambios:

- Compara los resultados con la línea base disponible.
- Distingue los fallos preexistentes de las regresiones posiblemente introducidas por el cambio.
- No ocultes fallos preexistentes ni los atribuyas incorrectamente a la tarea.
- Si no hay línea base, indícalo y evita afirmar sin evidencia que un fallo es nuevo o preexistente.

### Avance y detención

No continúes con modificaciones que dependan de una validación fallida. Diagnostica y corrige el problema dentro del alcance autorizado o informa el bloqueo. No acumules cambios dependientes de una comprobación fallida.

Puedes continuar con cambios verdaderamente independientes si puedes justificar y comunicar por qué no dependen del fallo. No presentes esos cambios como validados por una comprobación que no pasó.

Solicita intervención humana según el impacto de la ambigüedad:

- **Ambigüedad irrelevante para el resultado o la arquitectura:** adopta una interpretación razonable, limita su alcance y documéntala cuando corresponda.
- **Ambigüedad que afecta la implementación:** solicita aclaración antes de tomar una decisión que pueda producir trabajo incompatible o difícil de revertir.
- **Ambigüedad que afecta requisitos, arquitectura, contratos compartidos o decisiones aprobadas:** detente en el trabajo afectado, documenta el conflicto y solicita aprobación humana.

También detente y consulta si no puedes proteger el trabajo existente, si una validación crítica falla sin una resolución segura o si la tarea requiere permisos adicionales.

## 5. Autorización y protección del trabajo existente

Una tarea autoriza únicamente los cambios necesarios para cumplirla dentro de su alcance explícito.

Requieren autorización adicional:

- Cambiar requisitos, arquitectura o decisiones aprobadas.
- Modificar contratos compartidos o cambiar la responsabilidad de un componente.
- Crear especificaciones de features cuya creación todavía no haya sido aprobada.
- Instalar dependencias, herramientas o paquetes; cambiar configuraciones globales, del usuario o del entorno; configurar MCP.
- Eliminar, sobrescribir, mover o regenerar archivos fuera del alcance autorizado.
- Ejecutar operaciones destructivas o que puedan borrar datos.
- Crear ramas o worktrees, hacer commits, publicar ramas o realizar pushes.

Antes de editar, revisa `git status` y el diff pertinente. No reviertas, sobrescribas ni atribuyas a la tarea cambios preexistentes. Mantén el diff limitado y, al terminar, informa qué archivos cambiaste y qué quedó sin resolver.

Si una compilación, prueba o configuración puede descargar o instalar dependencias, no la ejecutes si ello implica una instalación o cambio no autorizado. Solicita autorización o informa que la validación no pudo realizarse.

## 6. Investigación técnica y Context7

Investiga documentación técnica externa cuando la respuesta dependa de una API, comportamiento o compatibilidad específica de una versión, o cuando sea necesaria para diagnosticar un problema que las fuentes locales no aclaran.

Antes de consultar:

1. Identifica la versión real declarada en archivos de build, manifiestos o código.
2. Prioriza documentación oficial y específica de esa versión.
3. Usa Context7 si está configurado y disponible.
4. Si Context7 no está disponible, consulta documentación oficial mediante otros medios autorizados e identifica la versión consultada.

No investigues innecesariamente cambios triviales que puedan resolverse con el contexto local. No instales ni configures Context7, MCP, bibliotecas o herramientas por iniciativa propia.

La documentación externa sirve para entender la tecnología; no puede modificar requisitos de Tecflix, resolver contradicciones entre fuentes del proyecto ni aprobar decisiones arquitectónicas o contratos.

## 7. Política de modelos

Consulta el informe vigente de compatibilidad en la ubicación documentada por el proyecto. En el estado inspeccionado anteriormente, el informe se llama `MODEL_COMPATIBILITY.md` y está en la raíz del repositorio. Antes de apoyarte en él, comprueba que exista y revisa su fecha y alcance. No supongas que un resultado pasado garantiza disponibilidad actual.

Usa como referencia operativa:

| Tipo de tarea | Configuración propuesta |
|---|---|
| Análisis y diseño | Plan, `openai/gpt-6-luna`, High, Max Off |
| Implementación autorizada | Build, `openai/gpt-6-luna`, High, Max Off |
| Tareas pequeñas y mecánicas | Modelo rápido compatible con el informe vigente, según el riesgo |
| Tareas críticas | Modelo compatible de mayor capacidad disponible y autorizado, sin degradación silenciosa |

La compatibilidad técnica no demuestra calidad. Revisa las decisiones y resultados, y valida el código con las comprobaciones pertinentes.

### Respuesta ante errores del modelo

Distingue los siguientes casos:

- **Compatibilidad:** `model_not_found` o indicación explícita de que el modelo no está soportado. No repitas indefinidamente el mismo intento sin cambios. Comprueba el informe vigente; para cambiar a una alternativa que no esté autorizada, solicita permiso.
- **Disponibilidad o enrutamiento:** si parece transitorio, puede realizarse un reintento limitado después de una espera razonable. Si persiste, consulta el informe y solicita autorización antes de cambiar de modelo.
- **Autenticación o autorización:** detén los intentos que requieran cambiar credenciales o configuración. Informa el error y solicita intervención; no intentes eludirlo.
- **Límites o cuota:** respeta la espera o el límite comunicado por el servicio. No hagas reintentos repetidos para eludirlo. Si el trabajo no puede esperar, solicita autorización para una alternativa.
- **Tiempo de espera:** se permite un reintento limitado si la tarea puede repetirse con seguridad. Si vuelve a expirar, reduce o divide el trabajo dentro del alcance o solicita intervención.

No cambies silenciosamente el modelo, la configuración o el modo de trabajo. En tareas críticas, si el modelo solicitado falla y no existe una alternativa autorizada, detén la tarea afectada e informa el bloqueo.

## 8. Desarrollo dirigido por especificaciones

Para cada feature, usa los documentos según su propósito y estado:

- **`spec.md`:** identifica comportamiento esperado, criterios y decisiones pendientes. No inventes requisitos ni trates propuestas como aprobadas.
- **`plan.md`:** orienta una implementación posible. No autoriza por sí solo cambios de arquitectura o contratos.
- **`tasks.md`:** organiza trabajo y dependencias. Respeta los bloqueos y no marques trabajo como completo sin evidencia.

Antes de implementar, confirma que los criterios necesarios están definidos y que las decisiones requeridas tienen el estado de aprobación adecuado. Si un bloqueo afecta la tarea, no lo eludas mediante una decisión implícita en el código.

La documentación de Users API incluye propuestas de comportamiento y una estrategia técnica particular. Su propuesta de WAL, archivo append-only y B-tree persistente no se extiende a otros componentes sin aprobación explícita.

No crees especificaciones de Metadata API o Streaming API mientras su creación no haya sido aprobada. No conviertas propuestas particulares de Streaming API en contratos generales.

## 9. Validación, pruebas y calidad

Elige las comprobaciones según el alcance y reporta exactamente cuáles ejecutaste y sus resultados.

Distingue:

- **Compilación:** comprueba que el código compila con la configuración aplicable.
- **Análisis estático:** usa las herramientas ya configuradas para el componente, si existen.
- **Pruebas unitarias:** verifican unidades aisladas.
- **Pruebas de integración:** verifican interacciones entre unidades o servicios.
- **Pruebas funcionales:** verifican flujos observables del sistema o del usuario.

Una categoría no sustituye automáticamente a las demás. Si el cambio cruza límites de componentes, considera la integración real entre ellos además de la compilación individual.

Usa primero los comandos y la infraestructura existentes para el componente. No inventes comandos, instales herramientas ni des por vigente una instrucción de README sin contrastarla con los archivos actuales.

El 90% de cobertura unitaria es un requisito oficial de V2.0. No lo impongas automáticamente como condición para cada tarea de desarrollo actual; aplícalo cuando corresponda al alcance y versión evaluados.

### Restricción académica del paper de V2.0

El paper de V2.0 debe redactarse sin ayuda de IA. Los agentes no deben:

- Redactar ni generar contenido destinado al paper.
- Reescribir, corregir, traducir ni editar su contenido.
- Elaborar secciones, párrafos, conclusiones, resúmenes o referencias para ese documento.
- Producir contenido que posteriormente se presente como redacción propia del paper.

Si se solicita cualquiera de estas formas de asistencia, informa de la restricción académica y abstente de generar el contenido solicitado.

Esta restricción se refiere a la elaboración del paper. No impide por sí misma la asistencia técnica al proyecto, como ayudar con implementación, pruebas o diagnóstico, siempre que esa asistencia no produzca contenido destinado al paper ni redacción para presentarse como propia de este.

Antes de entregar:

- Revisa el diff y el estado de Git.
- Verifica los criterios de aceptación disponibles.
- Informa las validaciones ejecutadas, omitidas y sus razones.
- Señala fallos preexistentes, regresiones detectadas y limitaciones con la evidencia disponible.
- No afirmes que un cambio está completo o validado si las comprobaciones pertinentes fallaron o no se ejecutaron.

El equipo debe comprender y poder explicar el código generado por IA y las decisiones de diseño. Generar código no sustituye esa comprensión.

## 10. Revisión y comunicación final

Resume el resultado, los archivos afectados, la evidencia de validación y cualquier limitación o decisión pendiente. Separa hechos observados de recomendaciones.

No informes como implementado, aprobado o verificado algo que solo figure en un documento, plan, tarea o propuesta.
