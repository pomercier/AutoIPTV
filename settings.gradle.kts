pluginManagement { repositories { google(); mavenCentral(); gradlePluginPortal() } }
dependencyResolutionManagement { 
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories { 
        google()
        mavenCentral()
        // Ajout de repos supplémentaires pour mieux trouver les dépendances
        maven("https://android.xfrog.app/releases")
    }
}

rootProject.name = "AutoIPTV"
include(":app")
