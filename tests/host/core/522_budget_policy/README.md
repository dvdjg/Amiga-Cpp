# HOST-522: política de degradación `BudgetPolicy`

## Qué cubre

Valida `eng/api/budget.hpp`: sin `tight` se mantienen animación, bob y partículas; con `tight` la política por defecto congela los tres; una política explícita puede mantener o desactivar cada uno por separado.

## Ejecución

```bash
bash tools/run-host-tests.sh tests/host/core/522_budget_policy
```

Salida esperada: `OK: BudgetPolicy resuelve degradación explícita.`
