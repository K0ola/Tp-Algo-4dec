#include <stdio.h>

#include "c-bd.h"

int main(void) {
    Database *db = db_create();

    Table *users = create_table_struct(db, "users(id INT, name TEXT(24), city TEXT(16), age INT)");
    if (users == NULL) {
        fprintf(stderr, "definition invalide\n");
        return 1;
    }

    struct { int id; const char *name, *city; int age; } data[] = {
        {1, "Alice", "Toulouse", 31},   {2, "Bob", "Bordeaux", 25},
        {3, "Julie", "Toulouse", 42},   {4, "Thomas", "Rennes", 19},
        {5, "Emma", "Bordeaux", 37},     {6, "Lucas", "Toulouse", 25},
        {7, "Marie", "Dijon", 55}, {8, "Nicolas", "Rennes", 28},
    };
    for (size_t i = 0; i < sizeof data / sizeof data[0]; i++) {
        Value row[] = { VAL_INT(data[i].id), VAL_TEXT(data[i].name),
                        VAL_TEXT(data[i].city), VAL_INT(data[i].age) };
        insert_row(users, row, 4);
    }

    printf("== SELECT * FROM users WHERE city = 'Toulouse'\n");
    Condition c1[] = { { "city", OP_EQ, VAL_TEXT("Toulouse"), {0} } };
    ResultSet rs = select_values(users, c1, 1);
    print_rows(users, &rs, NULL, 0);
    result_free(&rs);

    create_index(users, "id", INDEX_HASH);
    create_index(users, "age", INDEX_AVL);
    create_index(users, "city", INDEX_HASH);

    printf("== SELECT name, age FROM users WHERE id = 5\n");
    Condition c2[] = { { "id", OP_EQ, VAL_INT(5), {0} } };
    const char *proj[] = { "name", "age" };
    rs = select_values(users, c2, 1);
    print_rows(users, &rs, proj, 2);
    result_free(&rs);

    printf("== SELECT * FROM users WHERE age BETWEEN 25 AND 40\n");
    Condition c3[] = { { "age", OP_BETWEEN, VAL_INT(25), VAL_INT(40) } };
    rs = select_values(users, c3, 1);
    print_rows(users, &rs, NULL, 0);
    result_free(&rs);

    printf("== SELECT name FROM users WHERE city = 'Toulouse' AND age < 40\n");
    Condition c4[] = { { "city", OP_EQ, VAL_TEXT("Toulouse"), {0} },
                       { "age", OP_LT, VAL_INT(40), {0} } };
    const char *proj2[] = { "name" };
    rs = select_values(users, c4, 2);
    print_rows(users, &rs, proj2, 1);
    result_free(&rs);

    printf("== Definition invalide : %s\n",
           create_table_struct(db, "bad(id FLOAT)") ? "acceptee" : "refusee");
    Value mauvaise[] = { VAL_TEXT("x"), VAL_TEXT("y"), VAL_TEXT("z"), VAL_INT(1) };
    printf("== Insertion avec mauvais type : %s\n",
           insert_row(users, mauvaise, 4) == 0 ? "acceptee" : "refusee");

    printf("\n== UPDATE users SET city = 'Marseille' WHERE id = 5 : %ld ligne(s)\n",
           update_rows(users, c2, 1, "city", VAL_TEXT("Marseille")));
    Condition jeunes[] = { { "age", OP_LT, VAL_INT(25), {0} } };
    printf("== DELETE FROM users WHERE age < 25 : %ld ligne(s)\n\n", delete_rows(users, jeunes, 1));

    printf("== SELECT name, city, age FROM users ORDER BY age DESC LIMIT 3\n");
    const char *proj3[] = { "name", "city", "age" };
    rs = select_values(users, NULL, 0);
    order_rows(users, &rs, "age", 1, 3);
    print_rows(users, &rs, proj3, 3);
    result_free(&rs);

    Table *villes = create_table_struct(db, "villes(nom TEXT(16), departement INT)");
    Value toulouse[] = { VAL_TEXT("Toulouse"), VAL_INT(31) };
    Value bordeaux[] = { VAL_TEXT("Bordeaux"), VAL_INT(33) };
    insert_row(villes, toulouse, 2);
    insert_row(villes, bordeaux, 2);
    printf("== users JOIN villes ON users.city = villes.nom\n");
    JoinResult j;
    join_tables(users, "city", villes, "nom", &j);
    for (size_t k = 0; k < j.count; k++) {
        printf("%-14s%lld\n", get_value(users, j.left[k], 1).s,
               (long long)get_value(villes, j.right[k], 1).i);
    }
    join_free(&j);

    db_free(db);
    return 0;
}
