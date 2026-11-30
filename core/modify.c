#include <stdlib.h>
#include <string.h>

#include "index.h"

static int find_rows(Table *t, const Condition conds[], int n, ResultSet *rs) {
    if (t == NULL || n < 0 || n > CBD_MAX_CONDS) return 0;
    for (int i = 0; i < n; i++) {
        int col = column_index(t, conds[i].column);
        if (col < 0 || conds[i].v1.type != t->cols[col].type) return 0;
        if (conds[i].op == OP_BETWEEN && conds[i].v2.type != t->cols[col].type) return 0;
    }
    *rs = select_values(t, conds, n);
    return 1;
}

long delete_rows(Table *t, const Condition conds[], int n) {
    ResultSet rs = {0};
    if (!find_rows(t, conds, n, &rs)) return -1;

    for (size_t k = 0; k < rs.count; k++) {
        size_t id = rs.ids[k];
        for (int c = 0; c < t->ncols; c++) {
            if (t->indexes[c] != NULL) index_remove(t->indexes[c], get_value(t, id, c), id);
        }
        t->alive[id] = 0;
        result_push(t->unused, id);
    }

    long count = (long)rs.count;
    result_free(&rs);
    return count;
}

long update_rows(Table *t, const Condition conds[], int n, const char *column, Value value) {
    if (t == NULL) return -1;
    int col = column_index(t, column);
    if (col < 0 || value.type != t->cols[col].type) return -1;
    if (value.type == TYPE_TEXT && (value.s == NULL || strlen(value.s) + 1 > t->cols[col].size)) return -1;

    ResultSet rs = {0};
    value = value_copy(value);
    if (!find_rows(t, conds, n, &rs)) {
        value_free(value);
        return -1;
    }

    for (size_t k = 0; k < rs.count; k++) {
        size_t id = rs.ids[k];
        unsigned char *cell = t->rows + id * t->row_size + t->cols[col].offset;
        if (t->indexes[col] != NULL) index_remove(t->indexes[col], get_value(t, id, col), id);
        if (value.type == TYPE_INT) {
            memcpy(cell, &value.i, sizeof(int64_t));
        } else {
            memset(cell, 0, t->cols[col].size);
            strcpy((char *)cell, value.s);
        }
        if (t->indexes[col] != NULL) index_insert(t->indexes[col], get_value(t, id, col), id);
    }

    long count = (long)rs.count;
    result_free(&rs);
    value_free(value);
    return count;
}

typedef struct {
    Value key;
    size_t id;
} Sortable;

static int cmp_asc(const void *a, const void *b) {
    const Sortable *x = a, *y = b;
    int c = value_cmp(x->key, y->key);
    return c != 0 ? c : (x->id > y->id) - (x->id < y->id);
}

static int cmp_desc(const void *a, const void *b) {
    return cmp_asc(b, a);
}

int order_rows(const Table *t, ResultSet *rs, const char *column, int desc, size_t limit) {
    int col = column_index(t, column);
    if (col < 0) return -1;

    if (rs->count > 1) {
        Sortable *v = malloc(rs->count * sizeof *v);
        for (size_t k = 0; k < rs->count; k++) {
            v[k].key = get_value(t, rs->ids[k], col);
            v[k].id = rs->ids[k];
        }
        qsort(v, rs->count, sizeof *v, desc ? cmp_desc : cmp_asc);
        for (size_t k = 0; k < rs->count; k++) rs->ids[k] = v[k].id;
        free(v);
    }
    if (limit > 0 && limit < rs->count) rs->count = limit;
    return 0;
}

int join_tables(const Table *a, const char *col_a, const Table *b, const char *col_b, JoinResult *out) {
    memset(out, 0, sizeof *out);
    if (a == NULL || b == NULL) return -1;
    int ca = column_index(a, col_a);
    int cb = column_index(b, col_b);
    if (ca < 0 || cb < 0 || a->cols[ca].type != b->cols[cb].type) return -1;

    HashTable *h;
    int temporary = b->indexes[cb] == NULL || b->indexes[cb]->kind != INDEX_HASH;
    if (temporary) {
        h = hash_new();
        for (size_t r = 0; r < b->nrows; r++) {
            if (b->alive[r]) hash_insert(h, get_value(b, r, cb), r);
        }
    } else {
        h = b->indexes[cb]->hash;
    }

    ResultSet left = {0}, right = {0}, found = {0};
    for (size_t r = 0; r < a->nrows; r++) {
        if (!a->alive[r]) continue;
        found.count = 0;
        hash_find(h, get_value(a, r, ca), &found);
        for (size_t k = 0; k < found.count; k++) {
            result_push(&left, r);
            result_push(&right, found.ids[k]);
        }
    }

    result_free(&found);
    if (temporary) hash_free(h);
    out->left = left.ids;
    out->right = right.ids;
    out->count = left.count;
    return 0;
}

void join_free(JoinResult *j) {
    free(j->left);
    free(j->right);
    memset(j, 0, sizeof *j);
}
