import jetbrains.buildServer.configs.kotlin.*
import jetbrains.buildServer.configs.kotlin.buildSteps.script

version = "2025.07"

project {
    buildType {
        id("DarkHephy_StudioValidate")
        name = "Dark Hephy Studio Validation"
        vcs {
            root(DslContext.settingsRoot)
            cleanCheckout = true
        }
        requirements {
            equals("darkhephy.engine", "ue5-win64")
        }
        params {
            select("env.DARKHEPHY_INPUT_STUDIO_RECIPE", "@studio",
                label = "Environment recipe",
                options = listOf("@studio", "@engine.default"))
        }
        steps {
            script {
                name = "Validate assets"
                scriptContent = "darkhephy run studio_validate --out reports/run"
            }
        }
        artifactRules = "reports/** => validation"
    }
}
