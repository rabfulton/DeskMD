# Mermaid Diagram Showcase

Enable **Render Mermaid diagrams (uses local mmdr)** in **Settings (`Ctrl+,`)** to see these diagrams rendered live with DeskMD's active color scheme. Click any rendered diagram to edit its source, and click outside to re-render.

## 1. Flowchart with Subgraphs

```mermaid
flowchart LR
    subgraph Input["Markdown Source"]
        A[Edit Note] --> B{Mermaid Enabled?}
    end
    B -->|No| C[Syntax-Highlighted Code Block]
    B -->|Yes| D{Cache Hit?}
    D -->|Yes| E[Instant SVG Overlay]
    D -->|No| F[Run mmdr with Theme JSON]
    F --> G{Valid SVG?}
    G -->|Yes| E
    G -->|No| C
```

## 2. Sequence Diagram

```mermaid
sequenceDiagram
    participant User
    participant Editor as DeskMD Editor
    participant Cache as SVG Cache
    participant MMDR as mmdr (Rust)

    User->>Editor: Move cursor off mermaid block
    Editor->>Cache: Lookup SHA-256(source + theme)
    alt Cache miss
        Editor->>MMDR: diagram + theme JSON
        MMDR-->>Editor: Rendered SVG (~5 ms)
        Editor->>Cache: Store SVG
    end
    Cache-->>Editor: Local SVG URL
    Editor-->>User: Display theme-matched diagram
```

## 3. State Diagram

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Editing: User types
    Editing --> Saving: Autosave
    Saving --> Saved: OK
    Saving --> Conflict: Changed
    Saved --> [*]
    Conflict --> [*]
```

## 4. Class Diagram

```mermaid
classDiagram
    class NoteStore {
        +QString currentPath
        +openFile(path)
        +save()
        +selectPath(path)
    }
    class NoteDocument {
        +QTextDocument document
        +bool dirty
        +save(force)
        +reload(force)
    }
    class MarkdownHighlighter {
        +bool renderMermaid
        +highlightBlock(text)
    }
    class MermaidHelper {
        +resolve(source, palette, enabled)
        +cancelPending()
    }
    NoteStore "1" *-- "*" NoteDocument
    MarkdownHighlighter "1" *-- "1" MermaidHelper
```

## 5. Entity Relationship Diagram

```mermaid
erDiagram
    NOTE ||--o{ TAG : has
    NOTE ||--o{ ASSET : embeds
    FOLDER ||--o{ NOTE : contains
    NOTE {
        string path PK
        string title
        datetime modified
        bool rawMode
    }
    ASSET {
        string relativePath PK
        int width
        int height
    }
```
