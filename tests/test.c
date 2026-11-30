#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "index.h"

static int echecs = 0;

static void check(int cond, const char *msg) {
    if (!cond) {
        printf("ECHEC : %s\n", msg);
        echecs++;
    }
}

static uint64_t etat = 42;
static uint64_t rnd(void) {
    etat ^= etat << 13;
    etat ^= etat >> 7;
    etat ^= etat << 17;
    return etat;
}

static int cmp_size(const void *a, const void *b) {
    size_t x = *(const size_t *)a, y = *(const size_t *)b;
    return (x > y) - (x < y);
}

static int memes_lignes(ResultSet *a, ResultSet *b) {
    if (a->count != b->count) return 0;
    qsort(a->ids, a->count, sizeof *a->ids, cmp_size);
    qsort(b->ids, b->count, sizeof *b->ids, cmp_size);
    return a->count == 0 || memcmp(a->ids, b->ids, a->count * sizeof *a->ids) == 0;
}

static void test_parser(void) {
    Database *db = db_create();
    check(create_table_struct(db, "t1(a INT, b TEXT, c TEXT(8))") != NULL, "definition valide");
    check(create_table_struct(db, "t1(a INT)") == NULL, "nom de table en double");
    check(create_table_struct(db, "t2(a INT, a INT)") == NULL, "colonne en double");
    check(create_table_struct(db, "t3(a FLOAT)") == NULL, "type inconnu");
    check(create_table_struct(db, "t4(a INT") == NULL, "parenthese manquante");
    check(create_table_struct(db, "t5(a TEXT(0))") == NULL, "taille TEXT invalide");

    Table *t = db_get_table(db, "t1");
    Value ok[] = { VAL_INT(1), VAL_TEXT("x"), VAL_TEXT("12345678") };
    Value trop_long[] = { VAL_INT(1), VAL_TEXT("x"), VAL_TEXT("123456789") };
    Value mauvais_type[] = { VAL_TEXT("1"), VAL_TEXT("x"), VAL_TEXT("y") };
    check(insert_row(t, ok, 3) == 0, "insertion valide");
    check(insert_row(t, trop_long, 3) != 0, "TEXT trop long refuse");
    check(insert_row(t, mauvais_type, 3) != 0, "mauvais type refuse");
    check(insert_row(t, ok, 2) != 0, "mauvais nombre de colonnes refuse");
    db_free(db);
}

static void test_index(IndexKind kind) {
    Database *db = db_create();
    Table *t = create_table_struct(db, "t(k INT, s TEXT(8), v INT)");
    create_index(t, "k", kind);

    char buf[16];
    for (int i = 0; i < 3000; i++) {
        snprintf(buf, sizeof buf, "s%03d", (int)(rnd() % 200));
        Value row[] = { VAL_INT((int64_t)(rnd() % 500) - 250), VAL_TEXT(buf),
                        VAL_INT((int64_t)(rnd() % 100)) };
        insert_row(t, row, 3);
    }
    create_index(t, "s", kind);

    for (int q = 0; q < 300; q++) {
        Op op = (Op)(rnd() % 6);
        int64_t a = (int64_t)(rnd() % 600) - 300, b = a + (int64_t)(rnd() % 100);
        char sa[16], sb[16];
        snprintf(sa, sizeof sa, "s%03d", (int)(rnd() % 200));
        snprintf(sb, sizeof sb, "s%03d", (int)(rnd() % 200));
        if (strcmp(sa, sb) > 0) { char tmp[16]; strcpy(tmp, sa); strcpy(sa, sb); strcpy(sb, tmp); }

        Condition conds[3] = {
            { "k", op, VAL_INT(a), VAL_INT(b) },
            { "s", (Op)(rnd() % 6), VAL_TEXT(sa), VAL_TEXT(sb) },
            { "v", OP_LT, VAL_INT((int64_t)(rnd() % 100)), {0} },
        };
        for (int n = 1; n <= 3; n++) {
            ResultSet r1 = select_values(t, conds, n);
            ResultSet r2 = select_scan(t, conds, n);
            check(memes_lignes(&r1, &r2), index_kind_name(kind));
            result_free(&r1);
            result_free(&r2);
        }
    }
    db_free(db);
}

static void test_modifications(IndexKind kind) {
    Database *db = db_create();
    Table *t = create_table_struct(db, "t(k INT, s TEXT(8), v INT)");
    create_index(t, "k", kind);
    create_index(t, "s", kind);

    char buf[16];
    size_t vivantes = 0;
    for (int step = 0; step < 6000; step++) {
        int64_t k = (int64_t)(rnd() % 80);
        snprintf(buf, sizeof buf, "s%02d", (int)(rnd() % 40));
        Condition par_k = { "k", OP_EQ, VAL_INT(k), {0} };
        int action = (int)(rnd() % 10);

        if (action < 6) {
            Value row[] = { VAL_INT(k), VAL_TEXT(buf), VAL_INT((int64_t)(rnd() % 100)) };
            check(insert_row(t, row, 3) == 0, "insertion");
            vivantes++;
        } else if (action < 8) {
            long d = delete_rows(t, &par_k, 1);
            check(d >= 0, "suppression");
            vivantes -= (size_t)d;
        } else if (action == 8) {
            check(update_rows(t, &par_k, 1, "s", VAL_TEXT(buf)) >= 0, "mise a jour TEXT");
        } else {
            check(update_rows(t, &par_k, 1, "k", VAL_INT((int64_t)(rnd() % 80))) >= 0, "mise a jour INT");
        }

        if (step % 50 == 0) {
            Condition c[2] = {
                { "k", (Op)(rnd() % 6), VAL_INT(k), VAL_INT(k + 15) },
                { "s", (Op)(rnd() % 6), VAL_TEXT(buf), VAL_TEXT("s30") },
            };
            for (int i = 0; i < 2; i++) {
                ResultSet r1 = select_values(t, &c[i], 1);
                ResultSet r2 = select_scan(t, &c[i], 1);
                check(memes_lignes(&r1, &r2), "index apres modifications");
                result_free(&r1);
                result_free(&r2);
            }
            check(row_count(t) == vivantes, "nombre de lignes");
            if (kind == INDEX_AVL) {
                check(avl_check(t->indexes[0]->avl) >= 0, "AVL equilibre (k)");
                check(avl_check(t->indexes[1]->avl) >= 0, "AVL equilibre (s)");
            }
        }
    }

    check(delete_rows(t, NULL, 0) == (long)vivantes, "tout supprimer");
    check(row_count(t) == 0, "table vide");
    size_t positions = t->nrows;
    Value row[] = { VAL_INT(1), VAL_TEXT("x"), VAL_INT(2) };
    insert_row(t, row, 3);
    check(t->nrows == positions, "position reutilisee");
    check(update_rows(t, NULL, 0, "s", VAL_TEXT("trop long !")) == -1, "TEXT trop long");
    check(update_rows(t, NULL, 0, "zz", VAL_INT(1)) == -1, "colonne inconnue");
    db_free(db);
}

static void test_auto_reference(void) {
    Database *db = db_create();
    Table *t = create_table_struct(db, "t(s TEXT(8))");
    Value row[] = { VAL_TEXT("abc") };
    insert_row(t, row, 1);
    for (int i = 0; i < 100; i++) {
        Value copie[] = { get_value(t, 0, 0) };
        insert_row(t, copie, 1);
    }
    check(strcmp(get_value(t, 100, 0).s, "abc") == 0, "valeur recopiee");
    db_free(db);
}

static void test_tri_et_jointure(void) {
    Database *db = db_create();
    Table *a = create_table_struct(db, "a(id INT, k INT)");
    Table *b = create_table_struct(db, "b(id INT, k INT)");
    for (int i = 0; i < 300; i++) {
        Value ra[] = { VAL_INT(i), VAL_INT((int64_t)(rnd() % 40)) };
        insert_row(a, ra, 2);
        Value rb[] = { VAL_INT(i), VAL_INT((int64_t)(rnd() % 40)) };
        if (i < 200) insert_row(b, rb, 2);
    }
    Condition c = { "id", OP_LT, VAL_INT(20), {0} };
    delete_rows(b, &c, 1);

    size_t attendu = 0;
    for (size_t i = 0; i < 300; i++) {
        for (size_t j = 20; j < 200; j++) attendu += get_value(a, i, 1).i == get_value(b, j, 1).i;
    }
    for (int avec_index = 0; avec_index < 2; avec_index++) {
        if (avec_index) create_index(b, "k", INDEX_HASH);
        JoinResult j;
        check(join_tables(a, "k", b, "k", &j) == 0 && j.count == attendu, "jointure");
        for (size_t i = 0; i < j.count; i++) {
            check(get_value(a, j.left[i], 1).i == get_value(b, j.right[i], 1).i, "paire jointe");
        }
        join_free(&j);
    }

    ResultSet rs = select_values(a, NULL, 0);
    check(order_rows(a, &rs, "k", 1, 10) == 0 && rs.count == 10, "tri et limite");
    for (size_t i = 1; i < rs.count; i++) {
        check(get_value(a, rs.ids[i - 1], 1).i >= get_value(a, rs.ids[i], 1).i, "ordre decroissant");
    }
    check(order_rows(a, &rs, "zz", 0, 0) == -1, "tri sur colonne inconnue");
    result_free(&rs);
    db_free(db);
}

int main(void) {
    test_modifications(INDEX_HASH);
    test_modifications(INDEX_AVL);
    test_modifications(INDEX_LIST);
    test_auto_reference();
    test_tri_et_jointure();
    test_parser();
    test_index(INDEX_HASH);
    test_index(INDEX_AVL);
    test_index(INDEX_LIST);

    if (echecs == 0) {
        printf("Tous les tests sont passes.\n");
        return 0;
    }
    printf("%d test(s) en echec.\n", echecs);
    return 1;
}
