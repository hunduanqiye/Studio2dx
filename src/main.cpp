#include <QApplication>

#include "app/application_context.h"
#include "ui/main_window.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("Studio2dx");
    app.setOrganizationName("Studio2dx");
    app.setApplicationVersion("0.1.0");

    ApplicationContext context;
    MainWindow window(context);
    window.show();

    return app.exec();
}
